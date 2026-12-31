#ifndef PLAT_CAMERA_H
#define PLAT_CAMERA_H

/* Presets widescreen que preservam a proporção da cena no quadro 16:9. */
void plat_camera_init(void);
void plat_camera_apply(int single_screen);
void plat_camera_cycle(void);
const char *plat_camera_name(void);

#endif
