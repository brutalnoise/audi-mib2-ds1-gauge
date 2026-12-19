#ifndef DS1_FONTS_H
#define DS1_FONTS_H
typedef struct { short ch, w, h, xoff, yoff, adv; int off; } Glyph;   /* yoff: top relative to baseline */
typedef struct { short size, ascent, descent, count; const Glyph *g; const unsigned char *alpha; } Font;
extern const Font F_LABEL, F_SMALL, F_VALUE, F_BIG, F_CLVAL, F_CLBIG;
#endif
