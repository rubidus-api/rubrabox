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

/* n * num / den, rounded to the nearest. */
static long mm_scale(long n, long num, long den)
{
    return (long)(((long long)n * num + den / 2) / den);
}

static long mm_diff(long a, long b)
{
    return a > b ? a - b : b - a;
}

void rbx_mm_keep_ratio(long src_w, long src_h, int lead, long min_w, long min_h, long *w, long *h)
{
    if (src_w <= 0 || src_h <= 0)
        return;
    long cw = *w > 0 ? *w : 0;
    long ch = *h > 0 ? *h : 0;
    switch (lead) {
    case RBX_MM_LEAD_WIDTH:
        ch = mm_scale(cw, src_h, src_w);
        break;
    case RBX_MM_LEAD_HEIGHT:
        cw = mm_scale(ch, src_w, src_h);
        break;
    default:
        if (mm_diff(ch, mm_scale(cw, src_h, src_w)) <= 1 || mm_diff(cw, mm_scale(ch, src_w, src_h)) <= 1)
            break; /* already in shape: rounding is not a change */
        if ((long long)cw * src_h > (long long)ch * src_w)
            cw = mm_scale(ch, src_w, src_h);
        else
            ch = mm_scale(cw, src_h, src_w);
        break;
    }
    if (cw < min_w) {
        cw = min_w;
        ch = mm_scale(cw, src_h, src_w);
    }
    if (ch < min_h) {
        ch = min_h;
        cw = mm_scale(ch, src_w, src_h);
    }
    *w = cw;
    *h = ch;
}
