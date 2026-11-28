#include <pure/ui/view.hpp>

#include <algorithm>
#include <vector>

namespace pure
{
namespace
{
// Non-owning: a view adds itself on construction and removes itself on
// destruction. UI thread only, like everything else in the tree.
std::vector<view*>&
views()
{
    static std::vector<view*> list;
    return list;
}

// Snapshot, so a view may be created or destroyed by the callback.
template <typename F>
void
for_each_view(F f)
{
    auto const snapshot = views();
    for (auto* v : snapshot)
        if (std::find(views().begin(), views().end(), v) != views().end()) f(*v);
}
} // namespace

view::view()
{
    views().push_back(this);
}

view::view(view const&) : view()
{
}

view::~view()
{
    std::erase(views(), this);
}

void
view::refresh_all()
{
    for_each_view([](view& v) { v.refresh(); });
}

void
view::relayout_all()
{
    for_each_view([](view& v) { v.relayout(); });
}

void
view::request_frame_all()
{
    for_each_view([](view& v) { v.request_frame(); });
}
} // namespace pure
