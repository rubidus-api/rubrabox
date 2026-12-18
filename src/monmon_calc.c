#include "monmon_calc.h"

static long mm_width(RbxMmRect r)
{
    return r.right - r.left;
}

static long mm_height(RbxMmRect r)
{
    return r.bottom - r.top;
}

RbxMmRect rbx_mm_fit(RbxMmRect area, long src_w, long src_h)
{
    RbxMmRect out = {area.left, area.top, area.left, area.top};
    long aw = mm_width(area);
    long ah = mm_height(area);
    if (aw <= 0 || ah <= 0 || src_w <= 0 || src_h <= 0)
        return out;

    /* Compare aw/ah with src_w/src_h without division: wider than the source
     * means bars left and right, else bars above and below. */
    long long lhs = (long long)aw * src_h;
    long long rhs = (long long)ah * src_w;
    long w, h;
    if (lhs > rhs) {
        h = ah;
        w = (long)(rhs / src_h);
    } else {
        w = aw;
        h = (long)(lhs / src_w);
    }
    if (w < 1)
        w = 1;
    if (h < 1)
        h = 1;
    out.left = area.left + (aw - w) / 2;
    out.top = area.top + (ah - h) / 2;
    out.right = out.left + w;
    out.bottom = out.top + h;
    return out;
}

int rbx_mm_view_to_screen(RbxMmRect view, RbxMmRect mon, RbxMmPoint pt, RbxMmPoint *out)
{
    long vw = mm_width(view), vh = mm_height(view);
    long mw = mm_width(mon), mh = mm_height(mon);
    if (vw <= 0 || vh <= 0 || mw <= 0 || mh <= 0 || !out)
        return 0;
    if (pt.x < view.left || pt.x >= view.right || pt.y < view.top || pt.y >= view.bottom)
        return 0;
    /* The centre of the preview pixel, so the last pixel stays on the monitor
     * and a 1:1 preview maps each pixel to itself. */
    out->x = mon.left + (long)(((long long)(pt.x - view.left) * 2 + 1) * mw / ((long long)vw * 2));
    out->y = mon.top + (long)(((long long)(pt.y - view.top) * 2 + 1) * mh / ((long long)vh * 2));
    return 1;
}

int rbx_mm_screen_to_view(RbxMmRect view, RbxMmRect mon, RbxMmPoint pt, RbxMmPoint *out)
{
    long vw = mm_width(view), vh = mm_height(view);
    long mw = mm_width(mon), mh = mm_height(mon);
    if (vw <= 0 || vh <= 0 || mw <= 0 || mh <= 0 || !out)
        return 0;
    if (pt.x < mon.left || pt.x >= mon.right || pt.y < mon.top || pt.y >= mon.bottom)
        return 0;
    out->x = view.left + (long)((long long)(pt.x - mon.left) * vw / mw);
    out->y = view.top + (long)((long long)(pt.y - mon.top) * vh / mh);
    return 1;
}
