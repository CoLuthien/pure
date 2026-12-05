// System dialogs on Linux.
//
//  - File dialogs: the desktop portal (org.freedesktop.portal.FileChooser,
//    over D-Bus), which shows the desktop's own dialog. Without it (no
//    D-Bus at build time, or no portal running): zenity or kdialog.
//  - Message boxes: there is no portal for them, so zenity or kdialog,
//    whichever is installed (kdialog first on KDE).
//
// The dialog runs in another process. A worker thread waits for it while
// the UI thread stays in the event loop (run_modal_loop).

#include <pure/host/dialogs.hpp>

#include "modal.hpp"

#if defined(PURE_HAVE_DBUS)
#include <dbus/dbus.h>
#endif

#include <fcntl.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

extern char** environ;

namespace pure::host
{
namespace
{
// Runs job on a thread and keeps the event loop going until it is done.
// If the loop is stopped first (the application quits), cancel() must make
// job return soon.
template <typename Job, typename Cancel>
void
run_while_pumping(Job&& job, Cancel&& cancel)
{
    std::atomic<bool> finished{false};
    std::thread       worker{[&] {
        job();
        finished = true;
        wake_event_loop();
    }};
    run_modal_loop([&] { return finished.load(); });
    if (!finished) cancel();
    worker.join();
}

// "*.wav; *.flac" -> {"*.wav", "*.flac"}. "*.*" is Windows' way to say
// everything; here it would leave out the names without a dot, so: "*".
std::vector<std::string>
split_patterns(std::string_view patterns)
{
    std::vector<std::string> out;
    while (!patterns.empty())
    {
        std::size_t const end  = std::min(patterns.find(';'), patterns.size());
        std::string_view  item = patterns.substr(0, end);
        while (!item.empty() && item.front() == ' ') item.remove_prefix(1);
        while (!item.empty() && item.back() == ' ') item.remove_suffix(1);
        if (!item.empty()) out.emplace_back(item == "*.*" ? "*" : item);
        patterns.remove_prefix(std::min(end + 1, patterns.size()));
    }
    return out;
}

// Save dialogs here have no default extension of their own: it is added
// to the suggested name, and to the chosen one if it has none.
std::string
with_extension(std::string name, std::string_view extension)
{
    while (!extension.empty() && extension.front() == '.') extension.remove_prefix(1);
    if (name.empty() || extension.empty()) return name;
    if (std::filesystem::path{name}.has_extension()) return name;
    return name + '.' + std::string{extension};
}

// ---------------------------------------------------------------------------- helper programs

enum class dialog_tool
{
    none,
    zenity,
    kdialog
};

bool
in_path(char const* program)
{
    char const* path = std::getenv("PATH");
    if (!path) return false;
    for (std::string_view rest{path}; !rest.empty();)
    {
        std::size_t const end = std::min(rest.find(':'), rest.size());
        if (end > 0)
        {
            std::string const candidate = std::string{rest.substr(0, end)} + '/' + program;
            if (access(candidate.c_str(), X_OK) == 0) return true;
        }
        rest.remove_prefix(std::min(end + 1, rest.size()));
    }
    return false;
}

dialog_tool
find_dialog_tool()
{
    char const* desktop = std::getenv("XDG_CURRENT_DESKTOP");
    bool const  kde     = desktop && std::string_view{desktop}.find("KDE") != std::string_view::npos;
    bool const  zenity  = in_path("zenity");
    bool const  kdialog = in_path("kdialog");
    if (kdialog && (kde || !zenity)) return dialog_tool::kdialog;
    return zenity ? dialog_tool::zenity : dialog_tool::none;
}

struct process
{
    std::atomic<pid_t> pid{-1}; // while it runs
    int                status = -1; // exit code; -1: not run, or killed
    std::string        output;      // its standard output
};

// Runs the program and waits for it (worker thread).
void
run_process(process& p, std::vector<std::string> const& args)
{
    int fds[2];
    if (pipe2(fds, O_CLOEXEC) != 0) return;

    std::vector<char*> argv;
    for (auto const& a : args) argv.push_back(const_cast<char*>(a.c_str()));
    argv.push_back(nullptr);

    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, fds[1], STDOUT_FILENO);
    pid_t     pid     = -1;
    int const failure = posix_spawnp(&pid, argv[0], &actions, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&actions);
    close(fds[1]);
    if (failure != 0)
    {
        close(fds[0]);
        return;
    }
    p.pid = pid;

    char buf[4096];
    for (;;)
    {
        ssize_t const n = read(fds[0], buf, sizeof(buf));
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;
        p.output.append(buf, std::size_t(n));
    }
    close(fds[0]);
    p.pid = -1; // it is exiting: nothing left to cancel

    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    p.status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

// Runs the program while the event loop goes on. False if it could not run.
bool
run_tool(process& p, std::vector<std::string> const& args)
{
    run_while_pumping([&] { run_process(p, args); }, [&] {
        if (pid_t const pid = p.pid; pid > 0) kill(pid, SIGTERM);
    });
    return p.status >= 0;
}

// kdialog can be attached to an X11 window (the portal's "x11:<hex>").
void
add_kdialog_parent(std::vector<std::string>& args, std::string const& parent)
{
    if (!parent.starts_with("x11:")) return;
    args.emplace_back("--attach");
    args.push_back(std::to_string(std::strtoul(parent.c_str() + 4, nullptr, 16)));
}

std::vector<std::filesystem::path>
lines_to_paths(std::string_view output)
{
    std::vector<std::filesystem::path> paths;
    while (!output.empty())
    {
        std::size_t const end = std::min(output.find('\n'), output.size());
        if (end > 0) paths.emplace_back(std::string{output.substr(0, end)});
        output.remove_prefix(std::min(end + 1, output.size()));
    }
    return paths;
}

// File dialogs without the portal.
std::vector<std::filesystem::path>
run_tool_file_dialog(std::uintptr_t owner, file_dialog_kind kind, file_dialog_options const& o)
{
    dialog_tool const tool = find_dialog_tool();
    if (tool == dialog_tool::none)
    {
        std::fprintf(stderr,
                     "pure: no file dialog: neither the desktop portal nor zenity / kdialog "
                     "is available\n");
        return {};
    }

    // Where it starts: the folder (with a trailing slash), then the name.
    std::string start = o.folder.string();
    if (!start.empty() && start.back() != '/') start += '/';
    if (kind == file_dialog_kind::save) start += with_extension(o.file_name, o.default_extension);

    std::vector<std::string> args;
    if (tool == dialog_tool::zenity)
    {
        args = {"zenity", "--file-selection"};
        if (!o.title.empty()) args.push_back("--title=" + o.title);
        if (kind == file_dialog_kind::save)
        {
            args.emplace_back("--save");
            args.emplace_back("--confirm-overwrite"); // zenity 3; later ones always ask
        }
        if (kind == file_dialog_kind::folder) args.emplace_back("--directory");
        if (kind == file_dialog_kind::open && o.multiple)
        {
            args.emplace_back("--multiple");
            args.emplace_back("--separator=\n");
        }
        if (!start.empty()) args.push_back("--filename=" + start);
        if (kind != file_dialog_kind::folder)
            for (auto const& f : o.filters)
            {
                std::string filter = (f.name.empty() ? f.patterns : f.name) + " |";
                for (auto const& pattern : split_patterns(f.patterns)) filter += ' ' + pattern;
                args.push_back("--file-filter=" + filter);
            }
    }
    else
    {
        // Filters are left out: kdialog's filter syntax differs by version.
        args = {"kdialog"};
        if (!o.title.empty())
        {
            args.emplace_back("--title");
            args.push_back(o.title);
        }
        std::string const parent = acquire_parent_handle(owner);
        add_kdialog_parent(args, parent);
        release_parent_handle(owner);
        if (kind == file_dialog_kind::open && o.multiple)
        {
            args.emplace_back("--multiple");
            args.emplace_back("--separate-output");
        }
        args.emplace_back(kind == file_dialog_kind::save     ? "--getsavefilename"
                          : kind == file_dialog_kind::folder ? "--getexistingdirectory"
                                                             : "--getopenfilename");
        args.push_back(start.empty() ? "." : start);
    }

    process p;
    if (!run_tool(p, args) || p.status != 0) return {}; // cancelled (or failed)
    auto paths = lines_to_paths(p.output);
    if (kind == file_dialog_kind::save && !paths.empty())
        paths.front().replace_filename(
            with_extension(paths.front().filename().string(), o.default_extension));
    return paths;
}

// ---------------------------------------------------------------------------- desktop portal

#if defined(PURE_HAVE_DBUS)

constexpr char const* portal_name    = "org.freedesktop.portal.Desktop";
constexpr char const* portal_path    = "/org/freedesktop/portal/desktop";
constexpr char const* request_prefix = "/org/freedesktop/portal/desktop/request/";

struct portal_request
{
    portal_request(file_dialog_kind k, file_dialog_options const& o, std::string p)
        : kind{k}, options{o}, parent{std::move(p)}
    {
    }

    file_dialog_kind           kind;
    file_dialog_options const& options;
    std::string                parent;

    std::atomic<bool>                  cancel{false};
    bool                               unavailable = false; // no portal: try something else
    std::vector<std::filesystem::path> result;
};

// libdbus refuses (aborts on) strings that are not UTF-8.
char const*
checked(std::string const& s)
{
    return dbus_validate_utf8(s.c_str(), nullptr) ? s.c_str() : "";
}

// One entry of an a{sv} dictionary: fill appends the value.
template <typename Fill>
void
add_option(DBusMessageIter* dict, char const* key, char const* signature, Fill const& fill)
{
    DBusMessageIter entry, variant;
    dbus_message_iter_open_container(dict, DBUS_TYPE_DICT_ENTRY, nullptr, &entry);
    dbus_message_iter_append_basic(&entry, DBUS_TYPE_STRING, &key);
    dbus_message_iter_open_container(&entry, DBUS_TYPE_VARIANT, signature, &variant);
    fill(&variant);
    dbus_message_iter_close_container(&entry, &variant);
    dbus_message_iter_close_container(dict, &entry);
}

void
add_option(DBusMessageIter* dict, char const* key, std::string const& value)
{
    add_option(dict, key, "s", [&](DBusMessageIter* v) {
        char const* s = checked(value);
        dbus_message_iter_append_basic(v, DBUS_TYPE_STRING, &s);
    });
}

void
add_option(DBusMessageIter* dict, char const* key, bool value)
{
    add_option(dict, key, "b", [&](DBusMessageIter* v) {
        dbus_bool_t b = value;
        dbus_message_iter_append_basic(v, DBUS_TYPE_BOOLEAN, &b);
    });
}

// A path as the portal takes it: bytes, with the terminating zero.
void
add_path_option(DBusMessageIter* dict, char const* key, std::string const& path)
{
    add_option(dict, key, "ay", [&](DBusMessageIter* v) {
        DBusMessageIter bytes;
        char const*     data = path.c_str();
        dbus_message_iter_open_container(v, DBUS_TYPE_ARRAY, "y", &bytes);
        dbus_message_iter_append_fixed_array(&bytes, DBUS_TYPE_BYTE, &data, int(path.size() + 1));
        dbus_message_iter_close_container(v, &bytes);
    });
}

// filters: a(sa(us)), each a name and its patterns (0 = a glob).
void
add_filters(DBusMessageIter* dict, std::vector<file_filter> const& filters)
{
    add_option(dict, "filters", "a(sa(us))", [&](DBusMessageIter* v) {
        DBusMessageIter list;
        dbus_message_iter_open_container(v, DBUS_TYPE_ARRAY, "(sa(us))", &list);
        for (auto const& f : filters)
        {
            auto const patterns = split_patterns(f.patterns);
            if (patterns.empty()) continue;

            DBusMessageIter filter, globs;
            char const*     name = checked(f.name.empty() ? f.patterns : f.name);
            dbus_message_iter_open_container(&list, DBUS_TYPE_STRUCT, nullptr, &filter);
            dbus_message_iter_append_basic(&filter, DBUS_TYPE_STRING, &name);
            dbus_message_iter_open_container(&filter, DBUS_TYPE_ARRAY, "(us)", &globs);
            for (auto const& pattern : patterns)
            {
                DBusMessageIter glob;
                dbus_uint32_t   type = 0;
                char const* text = checked(pattern);
                dbus_message_iter_open_container(&globs, DBUS_TYPE_STRUCT, nullptr, &glob);
                dbus_message_iter_append_basic(&glob, DBUS_TYPE_UINT32, &type);
                dbus_message_iter_append_basic(&glob, DBUS_TYPE_STRING, &text);
                dbus_message_iter_close_container(&globs, &glob);
            }
            dbus_message_iter_close_container(&filter, &globs);
            dbus_message_iter_close_container(&list, &filter);
        }
        dbus_message_iter_close_container(v, &list);
    });
}

// "file:///a%20b" -> "/a b" (empty if it is not a local file).
std::filesystem::path
uri_to_path(std::string_view uri)
{
    constexpr std::string_view scheme = "file://";
    if (!uri.starts_with(scheme)) return {};
    uri.remove_prefix(scheme.size());
    std::size_t const slash = uri.find('/'); // after the (usually empty) host
    if (slash == std::string_view::npos) return {};
    uri.remove_prefix(slash);

    auto const hex = [](char ch) {
        return ch >= '0' && ch <= '9'   ? ch - '0'
               : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10
               : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10
                                        : -1;
    };
    std::string path;
    for (std::size_t i = 0; i < uri.size(); ++i)
    {
        if (uri[i] == '%' && i + 2 < uri.size() && hex(uri[i + 1]) >= 0 && hex(uri[i + 2]) >= 0)
        {
            path += char(hex(uri[i + 1]) * 16 + hex(uri[i + 2]));
            i += 2;
        }
        else
            path += uri[i];
    }
    return path;
}

// The Response signal: (u response, a{sv} results), with the chosen files
// in results["uris"]. response: 0 = chosen, anything else = cancelled.
void
read_response(DBusMessage* message, std::vector<std::filesystem::path>& paths)
{
    DBusMessageIter args;
    if (!dbus_message_iter_init(message, &args) ||
        dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_UINT32)
        return;
    dbus_uint32_t response = 1;
    dbus_message_iter_get_basic(&args, &response);
    if (response != 0 || !dbus_message_iter_next(&args) ||
        dbus_message_iter_get_arg_type(&args) != DBUS_TYPE_ARRAY)
        return;

    DBusMessageIter results;
    dbus_message_iter_recurse(&args, &results);
    for (; dbus_message_iter_get_arg_type(&results) == DBUS_TYPE_DICT_ENTRY;
         dbus_message_iter_next(&results))
    {
        DBusMessageIter entry, value, uris;
        dbus_message_iter_recurse(&results, &entry);
        char const* key = nullptr;
        dbus_message_iter_get_basic(&entry, &key);
        if (std::string_view{key} != "uris" || !dbus_message_iter_next(&entry)) continue;
        dbus_message_iter_recurse(&entry, &value);
        if (dbus_message_iter_get_arg_type(&value) != DBUS_TYPE_ARRAY) continue;
        dbus_message_iter_recurse(&value, &uris);
        for (; dbus_message_iter_get_arg_type(&uris) == DBUS_TYPE_STRING;
             dbus_message_iter_next(&uris))
        {
            char const* uri = nullptr;
            dbus_message_iter_get_basic(&uris, &uri);
            if (auto path = uri_to_path(uri); !path.empty()) paths.push_back(std::move(path));
        }
    }
}

void
watch_request(DBusConnection* bus, std::string const& path)
{
    std::string const rule = "type='signal',sender='" + std::string{portal_name} +
                             "',interface='org.freedesktop.portal.Request',member='Response',"
                             "path='" + path + "'";
    dbus_bus_add_match(bus, rule.c_str(), nullptr);
}

// Asks the portal for the dialog and waits for its answer (worker thread,
// with a connection of its own).
void
run_portal(portal_request& r)
{
    DBusError error;
    dbus_error_init(&error);
    DBusConnection* const bus = dbus_bus_get_private(DBUS_BUS_SESSION, &error);
    if (!bus)
    {
        dbus_error_free(&error);
        r.unavailable = true;
        return;
    }
    dbus_connection_set_exit_on_disconnect(bus, false);

    // The answer comes as a signal from a request object whose path is
    // known beforehand (our bus name and a token of our choice), so it is
    // watched before the call: no answer can be missed.
    static std::atomic<unsigned> counter{0};
    std::string const token = "pure" + std::to_string(getpid()) + "_" + std::to_string(++counter);
    std::string       sender = dbus_bus_get_unique_name(bus); // ":1.42" -> "1_42"
    sender.erase(0, 1);
    for (char& ch : sender)
        if (ch == '.') ch = '_';
    std::string request = request_prefix + sender + "/" + token;
    watch_request(bus, request);

    auto const& o    = r.options;
    bool const  save = r.kind == file_dialog_kind::save;
    DBusMessage* const call = dbus_message_new_method_call(
        portal_name, portal_path, "org.freedesktop.portal.FileChooser", save ? "SaveFile" : "OpenFile");
    {
        DBusMessageIter args, options;
        char const*     parent = checked(r.parent);
        char const*     title  = checked(o.title);
        dbus_message_iter_init_append(call, &args);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &parent);
        dbus_message_iter_append_basic(&args, DBUS_TYPE_STRING, &title);
        dbus_message_iter_open_container(&args, DBUS_TYPE_ARRAY, "{sv}", &options);
        add_option(&options, "handle_token", token);
        add_option(&options, "modal", true);
        if (r.kind == file_dialog_kind::open && o.multiple) add_option(&options, "multiple", true);
        if (r.kind == file_dialog_kind::folder) add_option(&options, "directory", true);
        if (r.kind != file_dialog_kind::folder && !o.filters.empty()) add_filters(&options, o.filters);
        if (!o.folder.empty()) add_path_option(&options, "current_folder", o.folder.string());
        if (save && !o.file_name.empty())
            add_option(&options, "current_name", with_extension(o.file_name, o.default_extension));
        dbus_message_iter_close_container(&args, &options);
    }
    DBusMessage* const reply = dbus_connection_send_with_reply_and_block(bus, call, -1, &error);
    dbus_message_unref(call);

    bool waiting = false;
    if (reply)
    {
        // Portals older than 0.9 chose the request's path themselves.
        char const* handle = nullptr;
        if (dbus_message_get_args(reply, nullptr, DBUS_TYPE_OBJECT_PATH, &handle, DBUS_TYPE_INVALID))
        {
            if (request != handle)
            {
                request = handle;
                watch_request(bus, request);
            }
            waiting = true;
        }
        dbus_message_unref(reply);
    }
    else
    {
        r.unavailable = true; // no portal, or one without a file chooser
        dbus_error_free(&error);
    }

    while (waiting)
    {
        if (r.cancel)
        {
            // The application is quitting: take the dialog down.
            DBusMessage* const close_call = dbus_message_new_method_call(
                portal_name, request.c_str(), "org.freedesktop.portal.Request", "Close");
            dbus_connection_send(bus, close_call, nullptr);
            dbus_message_unref(close_call);
            dbus_connection_flush(bus);
            break;
        }
        if (!dbus_connection_read_write(bus, 100)) break; // the bus went away
        while (DBusMessage* const message = dbus_connection_pop_message(bus))
        {
            char const* path = dbus_message_get_path(message);
            if (dbus_message_is_signal(message, "org.freedesktop.portal.Request", "Response") &&
                path && request == path)
            {
                read_response(message, r.result);
                waiting = false;
            }
            dbus_message_unref(message);
        }
    }

    dbus_connection_close(bus);
    dbus_connection_unref(bus);
}

#endif // PURE_HAVE_DBUS
} // namespace

std::vector<std::filesystem::path>
run_file_dialog(std::uintptr_t owner, file_dialog_kind kind, file_dialog_options const& options)
{
#if defined(PURE_HAVE_DBUS)
    portal_request request{kind, options, acquire_parent_handle(owner)};
    run_while_pumping([&] { run_portal(request); }, [&] { request.cancel = true; });
    release_parent_handle(owner);
    if (!request.unavailable)
    {
        // Not checked against existing files again: the dialog asked about
        // the name as it was typed.
        if (kind == file_dialog_kind::save && !request.result.empty())
        {
            auto& path = request.result.front();
            path.replace_filename(with_extension(path.filename().string(), options.default_extension));
        }
        return std::move(request.result);
    }
#endif
    return run_tool_file_dialog(owner, kind, options);
}

message_result
run_message_box(std::uintptr_t   owner,
                std::string_view title,
                std::string_view text,
                message_kind     kind,
                message_buttons  buttons)
{
    bool const serious = kind == message_kind::warning || kind == message_kind::error;
    process    p;

    switch (find_dialog_tool())
    {
    case dialog_tool::zenity: {
        // Its Yes / No are translated; the labels given here are not.
        std::vector<std::string> args{"zenity", "--title=" + std::string{title},
                                      "--text=" + std::string{text}, "--no-markup"};
        switch (buttons)
        {
        case message_buttons::ok:
            args.emplace_back(kind == message_kind::warning ? "--warning"
                              : kind == message_kind::error ? "--error"
                                                            : "--info");
            break;
        case message_buttons::ok_cancel:
            args.insert(args.end(), {"--question", "--ok-label=OK", "--cancel-label=Cancel"});
            break;
        case message_buttons::yes_no:
            args.emplace_back("--question");
            break;
        case message_buttons::yes_no_cancel:
            // An extra button prints its label and exits like Cancel.
            args.insert(args.end(), {"--question", "--ok-label=Yes", "--cancel-label=Cancel",
                                     "--extra-button=No"});
            break;
        }
        if (!run_tool(p, args)) break;
        switch (buttons)
        {
        case message_buttons::ok:
            return message_result::ok;
        case message_buttons::ok_cancel:
            return p.status == 0 ? message_result::ok : message_result::cancel;
        case message_buttons::yes_no:
            return p.status == 0 ? message_result::yes : message_result::no;
        case message_buttons::yes_no_cancel:
            return p.status == 0                 ? message_result::yes
                   : p.output.starts_with("No") ? message_result::no
                                                : message_result::cancel;
        }
        break;
    }
    case dialog_tool::kdialog: {
        std::vector<std::string> args{"kdialog", "--title", std::string{title}};
        add_kdialog_parent(args, acquire_parent_handle(owner));
        release_parent_handle(owner);
        switch (buttons)
        {
        case message_buttons::ok:
            args.emplace_back(kind == message_kind::warning ? "--sorry"
                              : kind == message_kind::error ? "--error"
                                                            : "--msgbox");
            break;
        case message_buttons::ok_cancel:
            args.emplace_back("--warningcontinuecancel");
            break;
        case message_buttons::yes_no:
            args.emplace_back(serious ? "--warningyesno" : "--yesno");
            break;
        case message_buttons::yes_no_cancel:
            args.emplace_back(serious ? "--warningyesnocancel" : "--yesnocancel");
            break;
        }
        args.emplace_back(text);
        if (!run_tool(p, args)) break;
        switch (buttons)
        {
        case message_buttons::ok:
            return message_result::ok;
        case message_buttons::ok_cancel:
            return p.status == 0 ? message_result::ok : message_result::cancel;
        case message_buttons::yes_no:
            return p.status == 0 ? message_result::yes : message_result::no;
        case message_buttons::yes_no_cancel:
            return p.status == 0   ? message_result::yes
                   : p.status == 1 ? message_result::no
                                   : message_result::cancel;
        }
        break;
    }
    case dialog_tool::none:
        break;
    }

    // Nothing to show it with (or the application is quitting).
    if (find_dialog_tool() == dialog_tool::none)
        std::fprintf(stderr,
                     "pure: no message box (install zenity or kdialog): %.*s: %.*s\n",
                     int(title.size()),
                     title.data(),
                     int(text.size()),
                     text.data());
    return message_result::cancel;
}
} // namespace pure::host
