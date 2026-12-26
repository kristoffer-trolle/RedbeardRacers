/* World check (round 40): finds places where the generated world does not fit together - and things that float or are
 * sunk into the ground - and photographs them.
 *   BRW_CHECK=<dir> (with BRW_SHOT=<any>.tga BRW_SHOT_FRAME=99999): writes <dir>/report.txt (every problem, worst first,
 *     with coordinates), then flies the camera to the worst ones and saves <dir>/check_NN.tga; quits when done.
 *     tools/dev/worldcheck_html.py <dir> makes PNGs + index.html of them.
 *   BRW_PLACECHECK=1: during a normal test run, logs people / traffic / parked cars standing in the air or in the ground. */
#ifndef BRW_WORLDCHECK_H
#define BRW_WORLDCHECK_H

#include "play.h"

int worldcheck_scan(const World *w, const char *dir);  /* the static checks: number of problem spots */
/* the photo tour: sets the camera for frame `frame`; 1 = save the picture now to `path` (after drawing), -1 = done */
int worldcheck_tour(int frame, Vec3 *eye, Vec3 *target, char *path, int path_size);
void worldcheck_dynamic(const Play *p, int frame); /* BRW_PLACECHECK: samples people and cars */
void worldcheck_dynamic_report(void);

#endif
