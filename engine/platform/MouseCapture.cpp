#include "engine/platform/MouseCapture.h"
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

void MouseCapture::moveToAnchor() {
  SetCursorPos(anchorX, anchorY);
  POINT point{anchorX, anchorY};
  GetCursorPos(&point);
  lastX = point.x;
  lastY = point.y;
}

void MouseCapture::start(long x, long y) {
  active = true;
  anchorX = x;
  anchorY = y;
  moveToAnchor();
}

void MouseCapture::startHere() {
  POINT point;
  if (GetCursorPos(&point))
    start(point.x, point.y);
}

void MouseCapture::poll(Input &input) {
  POINT point;
  if (!active || !GetCursorPos(&point) || (point.x == lastX && point.y == lastY))
    return;
  input.moveMouse(point.x - lastX, point.y - lastY);
  moveToAnchor();
}
