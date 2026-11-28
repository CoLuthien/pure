#pragma once

#include <pure/ui/proxy.hpp>
#include <pure/ui/text_layout.hpp>

#include <memory>
#include <string>

namespace pure
{
// Shows a short text near the mouse after it rests on the subject for
// `delay` seconds; hides when it leaves, on a click, a key or the wheel.
class PURE_API basic_tooltip : public proxy_base
{
public:
    explicit basic_tooltip(std::string text, double delay = 0.6);

    void               set_text(std::string text);
    std::string const& get_text() const;

    bool wants_control() const override { return true; }
    void draw(context const& ctx) override;
    bool click(context const& ctx, mouse_button btn) override;
    bool cursor(context const& ctx, point p, cursor_tracking status) override;

    struct bubble;

private:
    void hide(context const& ctx);

    std::shared_ptr<bubble> _bubble;
    double                  _delay;
    double                  _since   = 0;
    bool                    _pending = false;
    bool                    _shown   = false;
    point                   _mouse;
};

template <concepts::Element Subject>
inline auto
tooltip(Subject&& subject, std::string text, double delay = 0.6)
{
    return proxy<std::remove_cvref_t<Subject>, basic_tooltip>(
        std::forward<Subject>(subject), std::move(text), delay);
}
} // namespace pure
