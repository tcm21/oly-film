/* plugin/screenprobe under the E-P2 runtime simulator test (test_ep2.c, sim_screenprobe). */
#define plugin_main screenprobe_main
/* test_ep2.c dispatches these to the plugin under test */
#define oly_hookwrap_queue_send screenprobe_hookwrap_queue_send
#define oly_hookwrap_fn_release screenprobe_hookwrap_fn_release
#define oly_hookwrap_img_curve_build89 screenprobe_hookwrap_img_curve_build89
#define oly_hookwrap_img_curve_build screenprobe_hookwrap_img_curve_build
#include "../../../plugin/screenprobe/main.c"
