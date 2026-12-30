#pragma once
#include <hardware/camera3.h>
#include <hardware/camera_common.h>

/* a sensor (driver loaded) or the test picture (setprop debug.j3cam.test 1 before the camera provider starts) */
bool camerasUsable();
camera_metadata_t* buildCharacteristics(int camera);
int openCamera(const hw_module_t* module, int camera, hw_device_t** device);

/* module.cpp: flash LED of the camera; level 0..5 */
int setLed(int camera, int level);
void torchAvailable(int camera, bool available);
