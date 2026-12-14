#include "widgets.h"

#include "render/draw.h"
#include "ui/theme.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace ui
{
    using namespace render;
    using core::fade;
    using core::mix;
    using core::rgb;
    using core::withAlpha;

    namespace
    {
        // the label's baseline that centres the text's cap height in r
        float centredBaseline(Font font, float size, const Rect &r)
        {
            const FontMetrics m = metrics(font, size);
            return std::floor(r.cy() + (m.ascent - m.descent) * 0.5f + 0.5f);
        }

        void focusRing(const Rect &r, float amount, float radius)
        {
            if (amount <= 0.01f)
                return;
            const float g = px(3);
            outline({r.x - g, r.y - g, r.w + 2 * g, r.h + 2 * g}, withAlpha(theme::kAccent, 0.85f * amount), px(2),
                    radius + g);
        }

        struct ScrollState
        {
            float pos = 0, target = 0, content = 0;
            Rect view;
            float bar = 0;          // scrollbar visibility 0..1
            double lastScroll = -10;
            bool dragging = false;
            float dragMouse = 0, dragPos = 0;
            bool stick = true;      // at the end: a log follows it
            bool toEnd = false;
            uint64_t frame = 0;
        };
        std::unordered_map<Id, ScrollState> g_scrolls;
    }

    // ---- text -----------------------------------------------------------------------------------------------------

    void label(Font font, float size, Rect r, Color color, std::string_view text, Align align)
    {
        const std::string shown = ellipsize(font, size, text, r.w);
        const float w = measure(font, size, shown);
        const float x = align == Align::Left ? r.x : align == Align::Centre ? r.cx() - w * 0.5f : r.right() - w;
        drawText(font, size, x, centredBaseline(font, size, r), color, shown);
    }

    float paragraphHeight(Font font, float size, float width, std::string_view text, float lineHeight)
    {
        if (text.empty())
            return 0;
        return float(wrap(font, size, text, width).size()) * std::ceil(size * lineHeight);
    }

    float paragraph(Font font, float size, Rect r, Color color, std::string_view text, float lineHeight)
    {
        if (text.empty())
            return 0;
        const float step = std::ceil(size * lineHeight);
        const FontMetrics m = metrics(font, size);
        float y = r.y;
        for (const std::string &line : wrap(font, size, text, r.w))
        {
            drawText(font, size, r.x, y + std::floor((step + m.ascent - m.descent) * 0.5f), color, line);
            y += step;
        }
        return y - r.y;
    }

    namespace
    {
        constexpr float kTracking = 0.09f; // of the size

        std::string upper(std::string_view text)
        {
            std::string out(text);
            for (char &c : out)
                if (c >= 'a' && c <= 'z')
                    c = char(c - 'a' + 'A');
            return out;
        }
    }

    float capsWidth(float size, std::string_view text)
    {
        const std::string shown = upper(text);
        float w = 0;
        for (size_t at = 0; at < shown.size();)
        {
            const size_t start = at;
            nextCodepoint(shown, at);
            w += measure(kFontSemibold, size, std::string_view(shown).substr(start, at - start)) + size * kTracking;
        }
        return w > 0 ? w - size * kTracking : 0;
    }

    void caps(float size, Rect r, Color color, std::string_view text, Align align)
    {
        const std::string shown = upper(text);
        const float w = align == Align::Left ? 0 : capsWidth(size, text);
        float pen = align == Align::Left ? r.x : align == Align::Centre ? r.cx() - w * 0.5f : r.right() - w;
        // capitals alone: centred by their own height
        const FontMetrics m = metrics(kFontSemibold, size);
        const float cap = m.capHeight > 0 ? m.capHeight : m.ascent * 0.7f;
        const float baseline = std::floor(r.cy() + cap * 0.5f + 0.5f);
        for (size_t at = 0; at < shown.size();)
        {
            const size_t start = at;
            nextCodepoint(shown, at);
            pen = drawText(kFontSemibold, size, pen, baseline, color, std::string_view(shown).substr(start, at - start)) + size * kTracking;
        }
    }

    // ---- controls -------------------------------------------------------------------------------------------------

    // what a label shows: the text before "##" (what follows only tells widgets with the same text apart)
    std::string_view shownText(std::string_view label) { return label.substr(0, label.find("##")); }

    namespace
    {
        constexpr float kGhostPad = 10;

        // the square of a checkbox or a choice: t is how much it is on
        void checkSquare(float cx, float cy, float t, const Widget &w)
        {
            const float side = std::round(px(17)), x = std::round(cx - side * 0.5f), y = std::round(cy - side * 0.5f);
            outline({x, y, side, side}, mix(theme::border(), theme::kText, 0.8f * w.hover), hairline());
            const float in = std::round(px(4));
            if (t > 0.01f)
                rect({x + in, y + in, side - 2 * in, side - 2 * in}, fade(theme::kAccent, t));
            focusRing({x, y, side, side}, w.focus, px(theme::kRadius));
        }
    }

    float buttonWidth(std::string_view label, ButtonStyle style, float size)
    {
        const float s = size > 0 ? size : px(theme::kTextCaps);
        return std::ceil(capsWidth(s, shownText(label)) + (style == ButtonStyle::Ghost ? px(2 * kGhostPad) : s * 4));
    }

    bool button(std::string_view label, Rect r, ButtonStyle style, bool enabled, float size)
    {
        const Interaction in = interact(id(label), r, true, enabled);
        const Widget &w = *in.w;
        const float s = size > 0 ? size : px(theme::kTextCaps);
        const float radius = r.h * 0.5f;
        render::pushOpacity(enabled ? 1.0f : 0.4f);
        Color textColor = theme::kText;
        switch (style)
        {
        case ButtonStyle::Primary:
            rect(r, mix(mix(theme::kAccent, rgb(0xFFFFFF), 0.22f * w.hover), rgb(0x000000), 0.12f * w.press), radius);
            textColor = theme::kOnAccent;
            break;
        case ButtonStyle::Secondary:
        case ButtonStyle::Danger:
        {
            const Color edge = style == ButtonStyle::Danger ? theme::kBad : theme::border();
            const Color lit = style == ButtonStyle::Danger ? theme::kBad : theme::kText;
            const Color fill = theme::ink(0.05f * w.hover + 0.05f * w.press);
            rectEx(r, fill, fill, radius, mix(edge, lit, w.hover), hairline());
            if (style == ButtonStyle::Danger)
                textColor = theme::kBad;
            break;
        }
        case ButtonStyle::Ghost:
            textColor = mix(theme::kDim, theme::kText, w.hover);
            break;
        }
        caps(s, r, textColor, shownText(label), Align::Centre);
        render::popOpacity();
        focusRing(r, w.focus, radius);
        return in.clicked && enabled;
    }

    bool ButtonRow::left(std::string_view label, ButtonStyle style, bool enabled)
    {
        Rect b = core::cutLeft(r, buttonWidth(label, style));
        if (first && style == ButtonStyle::Ghost)
        {
            b.x -= px(kGhostPad);
            r.x -= px(kGhostPad);
            r.w += px(kGhostPad);
        }
        first = false;
        core::cutLeft(r, px(12));
        return button(label, core::centred(b, b.w, px(kButtonHeight)), style, enabled);
    }

    bool ButtonRow::right(std::string_view label, ButtonStyle style, bool enabled)
    {
        const Rect b = core::cutRight(r, buttonWidth(label, style));
        core::cutRight(r, px(12));
        return button(label, core::centred(b, b.w, px(kButtonHeight)), style, enabled);
    }

    bool checkbox(std::string_view idLabel, Rect r, bool &value, bool enabled)
    {
        const Interaction in = interact(id(idLabel), r, true, enabled);
        Widget &w = *in.w;
        if (in.clicked)
            value = !value;
        if (w.fresh)
            w.t = value ? 1.0f : 0.0f;
        animate(w.t, value ? 1.0f : 0.0f, 28);
        checkSquare(r.right() - px(9), r.cy(), w.t, w);
        return in.clicked;
    }

    bool choiceRow(std::string_view idLabel, Rect r, std::string_view title, std::string_view detail, bool selected,
                   bool enabled)
    {
        const Interaction in = interact(id(idLabel), r, true, enabled);
        Widget &w = *in.w;
        if (w.fresh)
            w.t = selected ? 1.0f : 0.0f;
        animate(w.t, selected ? 1.0f : 0.0f, 28);
        render::pushOpacity(enabled ? 1.0f : 0.45f);
        checkSquare(r.x + px(9), r.cy(), w.t, w);
        const float tx = r.x + px(34), tw = r.right() - tx;
        if (detail.empty())
            label(kFontBody, px(theme::kTextRow), {tx, r.y, tw, r.h}, theme::kText, title);
        else
        {
            label(kFontBody, px(theme::kTextRow), {tx, r.cy() - px(21), tw, px(22)}, theme::kText, title);
            label(kFontBody, px(theme::kTextBody), {tx, r.cy() + px(1), tw, px(20)}, theme::kDim, detail);
        }
        render::popOpacity();
        return in.clicked && enabled;
    }

    // ---- the dropdown ---------------------------------------------------------------------------------------------

    namespace
    {
        constexpr int kLayerList = 1; // over the page, under dialogs
        Id g_open = 0;                // the dropdown whose list is open
        uint64_t g_openFrame = 0;     // the last frame it was drawn
    }

    bool closeDropdown()
    {
        const bool open = g_open && g_openFrame + 1 >= state.frame;
        g_open = 0;
        return open;
    }

    bool dropdown(std::string_view idLabel, Rect r, const std::vector<std::string> &options, int &selected, bool enabled)
    {
        const Id wid = id(idLabel);
        const Interaction in = interact(wid, r, true, enabled);
        Widget &w = *in.w;
        if (g_open == wid && (w.fresh || !enabled))
            g_open = 0; // the page it was open on went away
        const int count = int(options.size());
        bool changed = false;
        const bool wasOpen = g_open == wid;
        if (in.clicked && !wasOpen)
        {
            g_open = wid;
            if (state.focusVisible && count > 0)
                requestFocus(id(idLabel, std::clamp(selected, 0, count - 1)));
        }
        else if (in.focused && state.focusVisible && !wasOpen)
        {
            // the arrows change the choice without opening the list
            const int next = selected + (platform::input.key(platform::kKeyDown) ? 1 : 0) - (platform::input.key(platform::kKeyUp) ? 1 : 0);
            if (next != selected && next >= 0 && next < count)
            {
                selected = next;
                changed = true;
            }
        }

        render::pushOpacity(enabled ? 1.0f : 0.4f);
        outline(r, mix(theme::border(), theme::kText, wasOpen ? 1.0f : w.hover), hairline(), px(theme::kRadius));
        const Rect inner = r.inset(px(12), 0);
        if (selected >= 0 && selected < count)
            label(kFontBody, px(theme::kTextBody), {inner.x, r.y, inner.w - px(22), r.h}, theme::kText, options[size_t(selected)]);
        drawIcon(kFontIcons, px(11), inner.right() - px(5), r.cy(), theme::kDim, theme::icon::kChevronDown);
        render::popOpacity();
        focusRing(r, w.focus, px(theme::kRadius));

        if (!wasOpen)
            return changed;
        g_openFrame = state.frame;
        const float item = px(36), listH = item * float(count) + px(8);
        // below the box, or above it where the window ends
        Rect list{r.x, r.bottom() + px(4), r.w, listH};
        if (list.bottom() + render::draw.dy > render::draw.height - px(8))
            list.y = r.y - px(4) - listH;
        const render::Layer previous = render::setLayer(render::Layer::Overlay);
        render::pushClipAbsolute({0, 0, render::draw.width, render::draw.height});
        beginLayer(kLayerList);
        // a click anywhere else closes it
        const Rect all = Rect{0, 0, render::draw.width, render::draw.height}.offset(-render::draw.dx, -render::draw.dy);
        if (interact(id("#outside"), all, false).pressed)
            g_open = 0;
        rect(list, theme::kRaised); // under the border too: what lies below doesn't show through it
        outline(list, theme::border(), hairline());
        for (int i = 0; i < count; ++i)
        {
            const Id itemId = id(idLabel, i);
            const Rect cell{list.x + hairline(), list.y + px(4) + item * float(i), list.w - 2 * hairline(), item};
            const Interaction it = interact(itemId, cell, true);
            rect(cell, theme::ink(0.08f * std::max(it.w->hover, it.w->focus)));
            if (i == selected)
                rect({cell.x, cell.y + px(8), px(3), cell.h - px(16)}, theme::kAccent);
            label(kFontBody, px(theme::kTextBody), cell.inset(px(12), 0), i == selected ? theme::kText : mix(theme::kDim, theme::kText, it.w->hover),
                  options[size_t(i)]);
            if (it.focused && state.focusVisible)
            {
                const int step = (platform::input.key(platform::kKeyDown) ? 1 : 0) - (platform::input.key(platform::kKeyUp) ? 1 : 0);
                if (step && i + step >= 0 && i + step < count)
                    requestFocus(id(idLabel, i + step));
            }
            if (it.clicked)
            {
                changed = selected != i;
                selected = i;
                g_open = 0;
                if (state.focusVisible)
                    requestFocus(wid);
            }
        }
        endLayer();
        render::popClip();
        render::setLayer(previous);
        return changed;
    }

    // ---- rows -----------------------------------------------------------------------------------------------------

    float rowHeight(float width, std::string_view detail, float controlWidth)
    {
        if (detail.empty())
            return px(54);
        const float textW = width - (controlWidth > 0 ? controlWidth + px(28) : 0);
        return px(18) + px(22) + px(3) + paragraphHeight(kFontBody, px(theme::kTextBody), textW, detail, 1.4f) + px(18);
    }

    Rect row(Rect r, float &y, std::string_view title, std::string_view detail, float controlWidth, float height, Color detailColor)
    {
        const float h = rowHeight(r.w, detail, controlWidth);
        const float textW = r.w - (controlWidth > 0 ? controlWidth + px(28) : 0);
        if (detail.empty())
            label(kFontBody, px(theme::kTextRow), {r.x, y, textW, h}, theme::kText, title);
        else
        {
            label(kFontBody, px(theme::kTextRow), {r.x, y + px(18), textW, px(22)}, theme::kText, title);
            paragraph(kFontBody, px(theme::kTextBody), {r.x, y + px(43), textW, 0}, detailColor ? detailColor : theme::kDim, detail, 1.4f);
        }
        const Rect control{r.right() - controlWidth, y, controlWidth, h};
        y = std::round(y + h);
        rect({r.x, y, r.w, hairline()}, theme::divider());
        y += hairline();
        return height > 0 ? core::centred(control, control.w, height) : control;
    }

    // ---- marks ----------------------------------------------------------------------------------------------------

    float notice(Rect r, Color color, std::string_view title, std::string_view text)
    {
        const float textW = r.w - px(40);
        const float h = px(16) + px(22) + (text.empty() ? 0 : px(4) + paragraphHeight(kFontBody, px(theme::kTextBody), textW, text)) + px(16);
        rect({r.x, r.y, r.w, h}, theme::ink(0.05f));
        rect({r.x, r.y, px(3), h}, color);
        label(kFontSemibold, px(theme::kTextRow), {r.x + px(20), r.y + px(16), textW, px(22)}, theme::kText, title);
        paragraph(kFontBody, px(theme::kTextBody), {r.x + px(20), r.y + px(42), textW, 0}, theme::kDim, text);
        return h;
    }

    void spinner(float cx, float cy, float radius, Color color, float thickness)
    {
        // a head that chases its tail: the arc grows and shrinks while it turns
        const float t = float(std::fmod(state.time, 1000.0));
        const float sweep = core::kPi * (0.35f + 0.55f * (0.5f + 0.5f * std::sin(t * 2.6f)));
        const float start = t * 5.2f + 0.6f * std::sin(t * 2.6f);
        arc(cx, cy, radius, thickness, start, sweep, color);
        keepAnimating();
    }

    void checkMark(float cx, float cy, float size, Color color, float thickness, float progress)
    {
        // two strokes drawn in order: the short one down, then the long one up
        const float ax = cx - size * 0.42f, ay = cy + size * 0.02f;
        const float bx = cx - size * 0.12f, by = cy + size * 0.30f;
        const float ex = cx + size * 0.44f, ey = cy - size * 0.30f;
        const float l1 = std::hypot(bx - ax, by - ay), l2 = std::hypot(ex - bx, ey - by);
        const float drawn = core::clamp01(progress) * (l1 + l2);
        if (drawn <= 0)
            return;
        const float f1 = std::min(drawn / l1, 1.0f);
        line(ax, ay, ax + (bx - ax) * f1, ay + (by - ay) * f1, thickness, color);
        if (drawn > l1)
        {
            const float f2 = std::min((drawn - l1) / l2, 1.0f);
            line(bx, by, bx + (ex - bx) * f2, by + (ey - by) * f2, thickness, color);
        }
    }

    void crossMark(float cx, float cy, float size, Color color, float thickness, float progress)
    {
        const float h = size * 0.32f;
        const float p1 = core::clamp01(progress * 2), p2 = core::clamp01(progress * 2 - 1);
        line(cx - h, cy - h, cx - h + 2 * h * p1, cy - h + 2 * h * p1, thickness, color);
        if (p2 > 0)
            line(cx + h, cy - h, cx + h - 2 * h * p2, cy - h + 2 * h * p2, thickness, color);
    }

    namespace
    {
        void drawStatus(Status status, float cx, float cy, float r, float appear)
        {
            if (appear <= 0.01f)
                return;
            const float thick = std::max(1.0f, r * 0.2f);
            render::pushOpacity(core::clamp01(appear * 1.6f));
            switch (status)
            {
            case Status::Checking: spinner(cx, cy, r * 0.8f, theme::kFaint, thick); break;
            case Status::Running: spinner(cx, cy, r * 0.8f, theme::kAccent, thick); break;
            case Status::Good: checkMark(cx, cy, r * 1.9f, theme::kGood, thick, appear); break;
            case Status::Warning:
                line(cx, cy - r * 0.75f, cx, cy + r * 0.2f, thick * 1.15f, theme::kWarn);
                circle(cx, cy + r * 0.72f, thick * 0.75f, theme::kWarn);
                break;
            case Status::Failed: crossMark(cx, cy, r * 2.0f, theme::kBad, thick, appear); break;
            case Status::Missing: arc(cx, cy, r * 0.8f, std::max(1.0f, thick * 0.75f), 0, 2 * core::kPi, theme::kFaint); break;
            }
            render::popOpacity();
        }
    }

    void statusMark(Id wid, float cx, float cy, float radius, Status status)
    {
        Widget &w = widget(wid);
        const int s = int(status);
        if (w.fresh || w.value < 0)
        {
            w.value = s;
            w.t = 1;
        }
        else if (w.value != s)
        {
            w.value = s;
            w.t = 0;
        }
        if (w.t < 1)
        {
            w.t = state.motion > 0 ? std::min(1.0f, w.t + state.dt / 0.35f) : 1.0f;
            keepAnimating();
        }
        drawStatus(status, cx, cy, radius, w.t);
    }

    void progressBar(Id wid, Rect r, float value)
    {
        Widget &w = widget(wid);
        rect(r, theme::ink(0.12f));
        if (value < 0)
        {
            // how far is not known: a band slides across
            const float phase = float(std::fmod(state.time / 1.5, 1.0));
            const float bw = r.w * 0.28f;
            pushClip(r);
            rect({r.x - bw + core::easeInOutCubic(phase) * (r.w + bw), r.y, bw, r.h}, theme::kAccent);
            popClip();
            keepAnimating();
            w.t = 0;
            return;
        }
        if (w.fresh)
            w.t = value;
        animate(w.t, core::clamp01(value), 6);
        rect({r.x, r.y, r.w * w.t, r.h}, theme::kAccent);
    }

    float rollingNumber(Id wid, Font font, float size, float x, float baseline, Color color, int value)
    {
        Widget &w = widget(wid);
        if (w.fresh)
            w.t = float(value);
        animate(w.t, float(value), 4.5f); // unhurried: a change of one takes about half a second to settle
        const float v = std::max(0.0f, w.t);
        const int shownMax = std::max(value, int(std::ceil(v)));
        int digits = 1;
        for (int n = shownMax; n >= 10; n /= 10)
            ++digits;
        const FontMetrics m = metrics(font, size);
        // digits are cap height tall: the strip steps a little more than that, and the clip hides the rest
        const float cap = m.capHeight > 0 ? m.capHeight : m.ascent * 0.7f;
        const float step = std::ceil(cap * 1.35f);
        float digitW = 0;
        for (char c = '0'; c <= '9'; ++c)
            digitW = std::max(digitW, measure(font, size, std::string(1, c)));
        // A digit leaving rises, blurs and fades; the one arriving comes up from below out of a blur into focus. The
        // fades do the edges; the clip (with room for the blur) only keeps the strip's far digits out.
        const float maxBlur = cap * 0.16f;
        pushClip({x - maxBlur - px(2), baseline - cap - cap * 0.5f, digitW * float(digits) + 2 * maxBlur + px(4), cap * 2.4f});
        for (int i = 0; i < digits; ++i)
        {
            const float place = std::pow(10.0f, float(digits - 1 - i));
            const float base = std::floor(v / place);
            const float rem = v - base * place;
            // an odometer: a digit turns only while the ones below it roll over from 9
            const float carry = rem > place - 1 ? rem - (place - 1) : 0;
            const float pos = std::fmod(base, 10.0f) + carry;
            const int d0 = int(std::floor(pos)) % 10;
            const float frac = pos - std::floor(pos);
            const float dx = x + float(i) * digitW;
            const bool leading = i < digits - 1 && v < place; // a digit the number has not reached yet
            const float alpha = leading ? core::clamp01(v / place) : 1.0f;
            const std::string a(1, char('0' + d0)), b(1, char('0' + (d0 + 1) % 10));
            const float ca = (digitW - measure(font, size, a)) * 0.5f, cb = (digitW - measure(font, size, b)) * 0.5f;
            // smooth in, smooth out: the blur and the fade lead a little at both ends of the move
            const float s = frac * frac * (3 - 2 * frac);
            // the one leaving is gone before the motion's slow tail, so no ghost lingers above
            drawText(font, size, dx + ca, baseline - frac * step, fade(color, alpha * (1 - s) * (1 - s)), a, maxBlur * std::sqrt(frac));
            if (frac > 0.001f)
                drawText(font, size, dx + cb, baseline + (1 - frac) * step, fade(color, alpha * s), b, maxBlur * std::sqrt(1 - frac));
        }
        popClip();
        return digitW * float(digits);
    }

    // ---- scrolling ------------------------------------------------------------------------------------------------

    float beginScroll(Id wid, Rect view, bool followEnd)
    {
        ScrollState &s = g_scrolls[wid];
        if (s.frame + 1 < state.frame)
        {
            s = ScrollState();
        }
        s.frame = state.frame;
        s.view = view;
        const float maxScroll = std::max(0.0f, s.content - view.h);
        const platform::Input &in = platform::input;
        if (in.wheel != 0 && mouseOver(view) && maxScroll > 0)
        {
            s.target -= in.wheel * px(72);
            s.lastScroll = state.wall;
        }
        if (s.toEnd)
        {
            s.target = maxScroll;
            s.toEnd = false;
        }
        if (followEnd && s.stick && !s.dragging && in.wheel == 0)
            s.target = maxScroll; // following the end while it is there
        s.target = std::clamp(s.target, 0.0f, maxScroll);
        if (state.motion <= 0)
            s.pos = s.target;
        else
            animate(s.pos, s.target, 18);
        s.stick = followEnd && s.target >= maxScroll - px(2);
        pushClip(view);
        pushOffset(0, -std::round(s.pos));
        return s.pos;
    }

    void endScroll(Id wid, float contentBottom)
    {
        ScrollState &s = g_scrolls[wid];
        popOffset();
        popClip();
        s.content = contentBottom - s.view.y;
        const float maxScroll = std::max(0.0f, s.content - s.view.h);
        if (maxScroll <= 0)
            return;
        // the scrollbar: shown while hovering the area or just after scrolling
        const float thumbH = std::max(px(28), s.view.h * s.view.h / s.content);
        const float y = s.view.y + (s.pos / maxScroll) * (s.view.h - thumbH);
        const Rect thumb{s.view.right() - px(7), y, px(4), thumbH};
        const Interaction in = interact(wid ^ 0x5C5C5C5Cull, thumb.inset(-px(4), 0), false);
        if (in.pressed)
        {
            s.dragging = true;
            s.dragMouse = platform::input.mouseY;
            s.dragPos = s.target;
        }
        if (!platform::input.down[platform::kMouseLeft])
            s.dragging = false;
        if (s.dragging)
        {
            s.target = std::clamp(s.dragPos + (platform::input.mouseY - s.dragMouse) * maxScroll / (s.view.h - thumbH), 0.0f, maxScroll);
            s.pos = s.target;
            s.lastScroll = state.wall;
        }
        const bool show = mouseOver(s.view) || s.dragging || state.wall - s.lastScroll < 1.0;
        if (state.wall - s.lastScroll < 1.0)
            wakeAt(s.lastScroll + 1.0);
        animate(s.bar, show ? 1.0f : 0.0f, show ? 16.0f : 5.0f);
        if (s.bar > 0.01f)
            rect(thumb.inset(-in.w->hover * px(1), 0), theme::ink((0.20f + 0.14f * in.w->hover) * s.bar));
    }

    void scrollToEnd(Id wid) { g_scrolls[wid].toEnd = true; }

    bool scrolledToEnd(Id wid)
    {
        auto it = g_scrolls.find(wid);
        return it == g_scrolls.end() || it->second.stick;
    }

    void logView(Id wid, Rect r, const std::deque<std::string> &lines)
    {
        rect(r, theme::kWell);
        const Rect view = r.inset(px(14), px(10));
        const float size = px(12.5f);
        const float step = std::ceil(px(19));
        const float pos = beginScroll(wid, view, true);
        const FontMetrics m = metrics(kFontMono, size);
        const size_t first = size_t(std::max(0.0f, std::floor(pos / step)));
        const size_t last = std::min(lines.size(), first + size_t(view.h / step) + 2);
        for (size_t i = first; i < last; ++i)
        {
            const float y = view.y + float(i) * step;
            const std::string &line = lines[i];
            // the tools' own tags a little brighter, errors red
            const bool error = line.find("error") != std::string::npos || line.find("ERROR") != std::string::npos ||
                               line.find("FAILED") != std::string::npos;
            const Color c = error ? theme::kBad : line.rfind("[", 0) == 0 ? theme::kDim : theme::kFaint;
            // monospace: only the characters that fit are drawn (the clip takes the last one's overhang)
            const size_t fits = size_t(view.w / std::max(1.0f, measure(kFontMono, size, "M"))) + 2;
            drawText(kFontMono, size, view.x, y + std::floor((step + m.ascent - m.descent) * 0.5f), c,
                     std::string_view(line).substr(0, std::min(line.size(), fits * 2)));
        }
        endScroll(wid, view.y + float(lines.size()) * step);
    }
}
