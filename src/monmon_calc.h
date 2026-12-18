#ifndef MONMON_CALC_H
#define MONMON_CALC_H

/* The Monitor Monitoring Tool's geometry (R1.26), free of Win32 so the host
 * tests can run it: where the preview sits in the window, and how a point maps
 * between the preview and the monitor it shows. Rectangles are half-open:
 * right and bottom are one past the last pixel, as Win32's RECT. */

typedef struct {
    long left, top, right, bottom;
} RbxMmRect;

typedef struct {
    long x, y;
} RbxMmPoint;

/* The largest rectangle with the source's aspect ratio that fits in the area,
 * centred; the rest of the area is the letterbox. An empty area or an empty
 * source gives an empty rectangle at the area's top-left. */
RbxMmRect rbx_mm_fit(RbxMmRect area, long src_w, long src_h);

/* A point on the preview to the same place on the monitor. Returns 0, leaving
 * *out alone, when the point is outside the preview (the letterbox included). */
int rbx_mm_view_to_screen(RbxMmRect view, RbxMmRect mon, RbxMmPoint pt, RbxMmPoint *out);

/* A point on the screen to the preview. Returns 0 when it is not on the
 * monitor. */
int rbx_mm_screen_to_view(RbxMmRect view, RbxMmRect mon, RbxMmPoint pt, RbxMmPoint *out);

/* Which side of a size leads when it is brought to the source's shape. */
enum { RBX_MM_LEAD_FIT = 0, RBX_MM_LEAD_WIDTH = 1, RBX_MM_LEAD_HEIGHT = 2 };

/* Brings *w x *h (a client size) to the source's shape. RBX_MM_LEAD_FIT takes
 * the largest such size inside it, but keeps a size already within a pixel of
 * the shape as it is; RBX_MM_LEAD_WIDTH keeps *w, RBX_MM_LEAD_HEIGHT keeps *h.
 * The result is then grown, still in shape, to at least min_w x min_h. An empty
 * source leaves the size alone. */
void rbx_mm_keep_ratio(long src_w, long src_h, int lead, long min_w, long min_h, long *w, long *h);

#endif /* MONMON_CALC_H */
