#include "card.h"
#include "desktop.h"

#include <algorithm>
#include <cmath>
#include <objidl.h>
#include <gdiplus.h>

namespace pantou {
using namespace Gdiplus;
using std::to_wstring;
namespace {

const Color Ink(21, 62, 57), Muted(69, 99, 89), Paper(255, 254, 245);
const Color Sky(255, 247, 224), Peach(255, 224, 172), Mint(121, 196, 156);
const Color Forest(37, 125, 104), Sun(255, 172, 67), Coral(175, 73, 33);

void dot(Graphics& g, Color color, REAL x, REAL y, REAL width, REAL height)
{
    SolidBrush brush(color);
    g.FillEllipse(&brush, x - width/2, y - height/2, width, height);
}

void stroke(Graphics& g, Color color, REAL width, REAL x, REAL y, REAL x2, REAL y2)
{
    Pen pen(color, width);
    pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    g.DrawLine(&pen, x, y, x2, y2);
}

void pill(Graphics& g, Color color, REAL x, REAL y, REAL w, REAL h)
{
    GraphicsPath path;
    path.AddArc(x, y, h, h, 90.0f, 180.0f);
    path.AddArc(x+w-h, y, h, h, -90.0f, 180.0f);
    path.CloseFigure();
    SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

const wchar_t* familyName(bool numbers)
{
    const auto* fallback = L"Arial";
    if (numbers) {
        for (auto name : {L"Segoe UI", L"Liberation Sans", L"Arial"})
            if (FontFamily(name).GetLastStatus() == Ok)
                return name;
    } else {
        for (auto name : {L"Microsoft YaHei UI", L"Microsoft YaHei", L"Noto Sans CJK SC", L"SimSun"})
            if (FontFamily(name).GetLastStatus() == Ok)
                return name;
    }
    return fallback;
}

void label(Graphics& g, const std::wstring& s, REAL x, REAL centerY, REAL width, REAL size,
           Color color, bool bold = false, bool center = false, bool numbers = false)
{
    static const wchar_t* ui = familyName(false);
    static const wchar_t* digit = familyName(true);
    StringFormat format(StringFormat::GenericTypographic());
    format.SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);
    format.SetAlignment(center ? StringAlignmentCenter : StringAlignmentNear);
    format.SetLineAlignment(StringAlignmentCenter);
    SolidBrush brush(color);
    for (;;) {
        Font font(numbers ? digit : ui, size, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        RectF measured;
        g.MeasureString(s.c_str(), -1, &font, PointF(0, 0), &format, &measured);
        if (measured.Width <= width || size <= 10.0f) {
            g.DrawString(s.c_str(), -1, &font, RectF(x, centerY - 32, width, 64), &format, &brush);
            return;
        }
        size -= 0.5f;
    }
}

void landscape(Graphics& g)
{
    // A little sunrise and two hills. All geometry is drawn in logical pixels.
    constexpr REAL cx = 275.0f, cy = 93.0f;
    for (int i = -3; i <= 3; ++i) {
        const float angle = i * 0.49f;
        const float x = std::sin(angle), y = -std::cos(angle);
        stroke(g, Sun, 3.6f, cx + x*35, cy + y*35, cx + x*41, cy + y*41);
    }
    dot(g, Sun, cx, cy, 56, 56);
    for (float dx : {-8.0f, 8.0f}) {
        dot(g, Ink, cx + dx, cy - 2, 3.8f, 6);
        dot(g, Color(253, 128, 77), cx + dx*1.7f, cy + 4, 7, 4);
    }
    Pen smile(Ink, 1.8f);
    smile.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    g.DrawArc(&smile, 271, 92, 8, 8, 24, 132);

    SolidBrush nearHill(Forest), farHill(Mint), pathColor(Color(192, 232, 181));
    GraphicsPath hill;
    hill.AddBezier(180, 136, 211, 102, 246, 95, 284, 110);
    hill.AddBezier(284, 110, 309, 121, 330, 109, 358, 96);
    hill.AddLine(358, 96, 358, 140);
    hill.AddLine(358, 140, 180, 140);
    hill.CloseFigure();
    g.FillPath(&farHill, &hill);
    hill.Reset();
    hill.AddBezier(226, 136, 274, 127, 292, 90, 358, 100);
    hill.AddLine(358, 100, 358, 140);
    hill.AddLine(358, 140, 226, 140);
    hill.CloseFigure();
    g.FillPath(&nearHill, &hill);
    hill.Reset();
    hill.AddBezier(277, 138, 306, 119, 317, 125, 330, 107);
    hill.AddBezier(330, 107, 324, 122, 309, 122, 302, 138);
    hill.CloseFigure();
    g.FillPath(&pathColor, &hill);
    for (int i = 0; i < 3; ++i) {
        const float x = 213.0f + 6*i;
        stroke(g, Forest, 1.8f, x, 124.0f - i*2, x-1, 120.0f - i*2);
    }
    for (auto p : {PointF(216, 67), PointF(230, 54)}) {
        stroke(g, Ink, 1.6f, p.X-5, p.Y-2, p.X, p.Y+1);
        stroke(g, Ink, 1.6f, p.X, p.Y+1, p.X+4, p.Y-3);
    }
}

}  // namespace

Card makeCard(const Calendar& calendar, const Profile& p, Now now, bool moving)
{
    using namespace std::chrono;
    auto t = calendar.at(now, p.endMinutes, p.workWeek);
    const auto date = year_month_day{now.day};
    Card c;
    c.date = to_wstring(unsigned(date.month())) + L" 月 " + to_wstring(unsigned(date.day()))
           + L" 日   周" + L"一二三四五六日"[weekday{now.day}.iso_encoding() - 1];
    c.status = !t.today.covered ? L"日历待更新" : t.today.makeup ? L"补班日"
             : t.today.holiday ? L"假期中" : t.today.working ? L"工作日" : L"休息日";
    const auto end = timeText(p.endMinutes*60).substr(0, 5);
    if (t.today.holiday) {
        const auto& h = *t.today.holiday;
        c.caption = h.name + L"  ·  第 " + to_wstring((now.day - h.start).count() + 1) + L" 天";
        c.headline = L"假期快乐";
    } else if (!t.today.working) {
        c.caption = L"把时间留给自己";
        c.headline = L"今天休息";
    } else if (t.secondsLeft == 0) {
        c.caption = end + L"  ·  今天辛苦了";
        c.headline = L"下班啦";
    } else {
        c.caption = L"距离下班   " + end;
        c.headline = timeText(t.secondsLeft);
    }
    if (moving) {
        c.status = L"移动中";
        c.date = L"拖动后松开保存，右击取消";
    }
    std::wstring rest = p.workWeek == DefaultWeek ? L"周末" : L"周休";
    c.metrics[0].title = (t.daysToRest == 0 ? rest : L"距" + rest)
                       + (t.restEstimated ? L"（估）" : L"");
    c.metrics[0].value = t.daysToRest == 0 ? rest + L"快乐" : to_wstring(t.daysToRest) + L" 天";
    if (t.next) {
        auto name = t.next->name.size() > 4 ? L"国庆中秋" : t.next->name;
        c.metrics[1] = t.holidayDaysLeft
            ? Metric{name + L" · 含今天", L"剩 " + to_wstring(t.holidayDaysLeft) + L" 天"}
            : Metric{L"距" + name, to_wstring(t.daysToHoliday) + L" 天"};
    } else {
        c.metrics[1] = {L"法定假期", L"待更新"};
    }
    c.metrics[2] = {L"年假余额", balanceText(p.halfDays) + L" 天"};
    return c;
}

void render(HDC dc, int width, int height, const Card& c)
{
    if (width < 1 || height < 1)
        return;
    HDC memory = CreateCompatibleDC(dc);
    auto bitmap = CreateCompatibleBitmap(dc, width, height);
    if (!memory || !bitmap) {
        if (memory) DeleteDC(memory);
        if (bitmap) DeleteObject(bitmap);
        return;
    }
    auto old = SelectObject(memory, bitmap);
    {
        Graphics g(memory);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.ScaleTransform(REAL(width) / desktop::Width, REAL(height) / desktop::Height);
        g.Clear(Paper);
        LinearGradientBrush background(PointF(0, 0), PointF(360, 140), Sky, Peach);
        g.FillRectangle(&background, -1, -1, desktop::Width+2, 136);
        landscape(g);
        SolidBrush foot(Paper);
        g.FillRectangle(&foot, -1, 134, desktop::Width+2, 80);

        label(g, L"盼头", 21, 25, 42, 17, Ink, true);
        dot(g, Muted, 69, 26, 3, 3);
        label(g, c.date, 80, 26, 173, 12.5f, Muted);
        const float pillWidth = c.status.size() > 3 ? 84.0f : 62.0f;
        pill(g, Ink, 336 - pillWidth, 14, pillWidth, 23);
        label(g, c.status, 336 - pillWidth, 25.5f, pillWidth, 12, Paper, true, true);
        label(g, c.caption, 22, 61, 179, 14, Muted);
        bool clock = c.headline.find(L':') != std::wstring::npos;
        label(g, c.headline, 20, 96, 185, clock ? 45.0f : 32.0f, Ink, true, false, clock);
        for (int i = 0; i < 3; ++i) {
            auto left = 7.0f + i*114;
            if (i != 0)
                stroke(g, Color(223, 229, 213), 1, left, 152, left, 194);
            label(g, c.metrics[i].title, left + 3, 157, 108, 13, Muted, false, true);
            label(g, c.metrics[i].value, left + 3, 184, 108, 21, i == 1 ? Coral : Ink, true, true);
        }
    }
    BitBlt(dc, 0, 0, width, height, memory, 0, 0, SRCCOPY);
    SelectObject(memory, old);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

}  // namespace pantou
