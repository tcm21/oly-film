/* plugin/keyprobe under the E-P2 runtime simulator test (test_ep2.c, sim_keyprobe). */
#define plugin_main keyprobe_main
/* test_ep2.c dispatches queue_send to the plugin under test (sim_queue_wrap) */
#define oly_hookwrap_queue_send keyprobe_hookwrap_queue_send
#include "../../../plugin/keyprobe/main.c"
