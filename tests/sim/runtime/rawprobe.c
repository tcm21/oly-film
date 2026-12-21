/* plugin/rawprobe under the E-P2 runtime simulator test (test_ep2.c, sim_rawprobe). */
#define plugin_main rawprobe_main
/* test_ep2.c dispatches these to the plugin under test */
#define oly_hookwrap_queue_send rawprobe_hookwrap_queue_send
#define oly_hookwrap_img_curve_build89 rawprobe_hookwrap_img_curve_build89
#define oly_hookwrap_img_curve_build rawprobe_hookwrap_img_curve_build
#define oly_hookwrap_exif_serialize rawprobe_hookwrap_exif_serialize
/* the plugin takes osdtext.c in; the simulator already links filmlook's copy */
#define osdtext_render rawprobe_osdtext_render
#define osdtext_paint rawprobe_osdtext_paint
#define osdtext_restore rawprobe_osdtext_restore
#define osdtext_swap rawprobe_osdtext_swap
#define osdtext_intact rawprobe_osdtext_intact
#define osdtext_covered rawprobe_osdtext_covered
#define osdtext_fill rawprobe_osdtext_fill
#define osdtext_full_screen rawprobe_osdtext_full_screen
#define osdtext_opaque rawprobe_osdtext_opaque
#define osdtext_menu rawprobe_osdtext_menu
#define osdtext_tag_screen rawprobe_osdtext_tag_screen
#define osdtext_tag_free rawprobe_osdtext_tag_free
#define osdtext_tag_paint rawprobe_osdtext_tag_paint
#define osdtext_tag_erase rawprobe_osdtext_tag_erase
#define osdtext_raw_dialog rawprobe_osdtext_raw_dialog
#define osdtext_raw_title rawprobe_osdtext_raw_title
#define osdtext_column_erase rawprobe_osdtext_column_erase
#define osdtext_raw_glyphs rawprobe_osdtext_raw_glyphs
#include "../../../plugin/rawprobe/main.c"
