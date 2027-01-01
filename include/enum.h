#ifndef ENUM_H
#define ENUM_H

typedef enum {
  PASS_NONE = 0,
  PASS_TOP = 1 << 0,
  PASS_BOTTOM = 1 << 1,
  PASS_LEFT = 1 << 2,
  PASS_RIGHT = 1 << 3,
} PassableFrom;

#endif
