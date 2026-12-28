/* tune.h - what can be turned while the game runs. The numbers live in view.marshal and nowhere else;
   the client reads them again for every picture. tune.c is its own unit because marshal.h brings its own type names. */
#ifndef LR_TUNE_H
#define LR_TUNE_H
typedef struct {
    float camera_distance, camera_height, fov, look_speed, bloom, saturation, grass, sight, shadow, shake, lag_ticks, catch_up, ui_scale, render_scale;
} View_Tune;
typedef struct { void *handle, *ui; } Tune;

/* Reads path, or writes the defaults there. */
void tune_open(Tune *t, const char *path);
/* After the code was swapped: members added since are created with their defaults. */
void tune_refresh(Tune *t);
void tune_read(const Tune *t, View_Tune *out);
/* The radial controls over the picture. Returns 1 while they want the pointer. */
int  tune_draw(Tune *t, int width, int height);
#endif
