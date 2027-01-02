// The tracks. Each P is a piece: rings, turn and slope in degrees, half width, bend (4 is a half pipe, 8 a tube), what it
// has, and its kind and layout.
#pragma once
#define P(n, turn, slope, w, bend, what, more) {n, (turn) / 3, slope, ((w) - 3) << 4 | (bend), what, more}
#define START P(12, 0, 0, 10, 0, Rails, StartP)
#define END P(18, 0, 0, 12, 0, Rails, FinishP), P(18, 0, 0, 14, 2, Rails, 0), {0}
#define BOXES P(10, 0, -4, 9, 0, Rails, ItemsP)
#define LOOP P(28, 0, 0, 8, 2, 0, Loop)
static const Piece meadows[] = {START, P(14, 0, -12, 9, 0, Rails, GemsP), P(18, 60, -8, 9, 0, Rails, 0), BOXES,
    P(20, -90, -8, 10, 2, Rails, GemsP), P(10, 0, 4, 9, 0, Rails | Boost, 0), P(6, 0, 14, 8, 0, Rails | Ramp, 0), P(7, 0, 0, 8, 0, 0, Gap),
    P(14, 0, -12, 12, 0, Rails, 0), P(16, 45, -6, 14, 4, 0, GemsP), P(14, -45, -6, 14, 4, 0, GemsP), BOXES,
    P(18, 0, -8, 10, 0, Rails, PostsP), P(20, 120, -7, 9, 0, Rails, 0), P(16, 0, -10, 9, 0, 0, Hole), BOXES,
    P(22, -120, -8, 9, 0, Rails, GemsP), P(14, 0, -14, 9, 0, Rails | Boost, 0), LOOP, P(12, 0, -6, 9, 0, Rails, 0),
    P(20, 60, -9, 9, 0, Rails, ItemsP), P(24, 0, -6, 18, 8, 0, GemsP), P(14, 0, -8, 10, 0, Rails, WallP), P(18, -60, -6, 9, 0, Rails, 0),
    P(12, 0, -12, 9, 0, Rails | Boost, 0), END};
static const Piece canyons[] = {START, P(14, 0, -14, 9, 0, Rails, GemsP), P(16, -75, -8, 9, 0, Rails, 0), P(14, 0, -6, 11, 0, Rails, PostsP),
    P(16, 75, -8, 9, 0, Rails, 0), BOXES, P(8, 0, 10, 8, 0, Rails | Ramp | Boost, 0), P(8, 0, 0, 8, 0, 0, Gap), P(14, 0, -10, 13, 0, Rails, 0),
    P(24, 150, -7, 12, 3, Rails, GemsP), P(12, 0, -5, 9, 0, 0, Beam), BOXES, P(20, -120, -9, 10, 0, Rails, 0), P(16, 0, -8, 13, 4, 0, GemsP),
    P(14, 45, -6, 13, 4, 0, 0), P(10, 0, 6, 9, 0, Rails | Boost, 0), P(6, 0, 16, 8, 0, Rails | Ramp, 0), P(9, 0, 0, 8, 0, 0, Gap),
    P(16, 0, -12, 13, 0, Rails, PostsP), P(18, -90, -6, 9, 0, Rails, 0), BOXES, P(16, 0, -7, 9, 0, 0, Beams), P(22, 120, -8, 10, 2, Rails, GemsP),
    P(14, 0, -12, 9, 0, Rails | Boost, 0), P(18, -45, -5, 10, 0, Rails, WallP), P(12, 0, -10, 9, 0, Rails | Boost, 0), END};
static const Piece passes[] = {START, P(12, 0, -10, 10, 0, Rails, GemsP), P(22, 105, -8, 11, 2, Rails, IceP), BOXES, P(20, -105, -8, 11, 2, Rails, IceP),
    P(12, 0, -5, 9, 0, Rails | Boost, 0), P(18, 45, -4, 12, 0, Rails, IceP), P(12, 0, -8, 9, 0, Rails | Boost, 0), P(8, 0, 12, 9, 0, Rails | Ramp, 0), P(7, 0, 0, 8, 0, 0, Gap),
    P(14, 0, -12, 13, 0, Rails, 0), P(22, -150, -10, 13, 4, 0, GemsP), BOXES, P(26, 0, -6, 16, 8, 0, GemsP), P(14, 0, -5, 10, 0, Rails, WallP), P(14, 0, -6, 10, 0, 0, Hole),
    P(20, 90, -9, 9, 0, Rails, 0), P(26, -180, -8, 11, 2, Rails, IceP), BOXES, P(14, 0, -12, 9, 0, Rails | Boost, 0),
    P(18, 60, -6, 10, 0, Rails, GemsP), P(14, 0, -8, 11, 0, 0, Beams), P(12, 0, -10, 9, 0, Rails | Boost, 0), END};
static const Piece skyways[] = {START, P(16, 0, -10, 9, 0, Rails | Boost, GemsP), LOOP, BOXES, P(20, -90, -8, 9, 0, Rails, 0), P(18, 0, -6, 9, 0, Rails, SpinP),
    P(20, -90, -8, 9, 0, Rails, GemsP), P(24, 0, -4, 9, 0, 0, Twist), BOXES, P(8, 0, 12, 8, 0, Rails | Ramp | Boost, 0), P(9, 0, 0, 8, 0, 0, Gap),
    P(14, 0, -12, 12, 0, Rails, 0), P(26, 180, -8, 10, 2, Rails, GemsP), LOOP, P(12, 0, -5, 9, 0, Rails, ItemsP), P(16, -60, -6, 9, 0, Rails | Boost, 0),
    P(20, 0, -5, 16, 8, 0, GemsP), P(18, 60, -7, 9, 0, Rails, SpinP), P(14, 0, -12, 9, 0, Rails | Boost, 0), END};
static const Piece reefs[] = {START, P(14, 0, -10, 10, 0, Rails, GemsP), P(26, 60, -6, 17, 8, 0, GemsP), BOXES, P(22, -120, -7, 13, 4, 0, GemsP),
    P(18, 0, -6, 10, 0, Rails, SwingP), P(20, 90, -8, 10, 2, Rails, 0), BOXES, P(14, 0, -6, 10, 0, 0, Hole), P(16, -60, -7, 13, 3, Rails, GemsP),
    P(8, 0, 10, 9, 0, Rails | Ramp, 0), P(7, 0, 0, 8, 0, 0, Gap), P(14, 0, -10, 13, 0, Rails, 0), P(30, 0, -8, 17, 8, 0, GemsP), BOXES,
    P(28, 210, -7, 12, 2, Rails, GemsP), P(16, 0, -5, 10, 0, Rails, WallP), P(18, 0, -6, 10, 0, Rails, SwingP), P(16, -60, -8, 10, 0, Rails | Boost, 0), END};
static const Piece forges[] = {START, P(14, 0, -12, 9, 0, Rails, GemsP), P(16, 75, -8, 9, 0, Rails, RoughP), P(18, 0, -5, 9, 0, Rails, SpinP), BOXES,
    P(16, -75, -8, 9, 0, Rails, 0), P(12, 0, -5, 10, 0, 0, LeftHalf), P(12, 0, -5, 10, 0, 0, RightHalf), P(14, 0, -8, 10, 0, Rails, GemsP),
    P(22, -150, -8, 11, 2, Rails, 0), P(18, 0, -5, 10, 0, Rails, SwingP), BOXES, P(10, 0, 8, 8, 0, Rails | Boost, 0), P(6, 0, 18, 8, 0, Rails | Ramp, 0),
    P(10, 0, 0, 8, 0, 0, Gap), P(16, 0, -12, 14, 0, Rails, RoughP), P(24, 150, -9, 13, 4, 0, GemsP), P(14, 0, -6, 10, 0, Rails, WallP),
    P(14, 0, -6, 9, 0, 0, ThinLeft), BOXES, P(18, -90, -9, 9, 0, Rails, 0), P(20, 0, -6, 10, 0, Rails, SpinP), P(14, 0, -12, 9, 0, Rails | Boost, 0), END};
static const Piece roads[] = {START, P(16, 0, -8, 10, 0, 0, GemsP), P(22, -105, -6, 12, 2, 0, 0), P(26, 0, -3, 9, 0, 0, Twist), P(10, 0, -4, 10, 0, 0, ItemsP),
    P(20, 105, -7, 12, 2, 0, GemsP), P(14, 0, -6, 9, 0, 0, Beam), LOOP, P(10, 0, -4, 10, 0, 0, ItemsP), P(7, 0, 12, 9, 0, Ramp | Boost, 0), P(9, 0, 0, 8, 0, 0, Gap),
    P(14, 0, -10, 13, 0, 0, 0), P(26, 165, -8, 12, 3, 0, GemsP), P(14, 0, -5, 10, 0, 0, Beams), P(10, 0, -4, 10, 0, 0, ItemsP), P(26, 0, -3, 9, 0, 0, Twist),
    P(22, -165, -8, 12, 3, 0, GemsP), P(8, 0, 12, 9, 0, Ramp | Boost, 0), P(10, 0, 0, 8, 0, 0, Gap), P(16, 0, -10, 14, 0, 0, 0), LOOP, P(14, 0, -8, 9, 0, Boost, 0), END};
static const Piece towers[] = {START, P(14, 0, -10, 9, 0, Rails, GemsP), P(40, 360, -7, 9, 0, Rails, 0), BOXES, P(18, 0, -4, 10, 0, Rails, SpinP),
    P(16, -90, -7, 9, 0, Rails, GemsP), P(20, 0, -5, 10, 0, Rails, SwingP), BOXES, P(20, -180, -9, 11, 2, Rails, 0), P(14, 0, -5, 10, 0, Rails, PostsP),
    P(12, 0, -5, 9, 0, 0, Beams), P(8, 0, 12, 8, 0, Rails | Ramp | Boost, 0), P(8, 0, 0, 8, 0, 0, Gap), P(14, 0, -10, 13, 0, Rails, 0),
    P(40, -360, -8, 10, 2, Rails, GemsP), BOXES, P(18, 0, -4, 10, 0, Rails, SpinP), P(18, 90, -8, 9, 0, Rails, 0), P(14, 0, -5, 10, 0, Rails, WallP),
    P(14, 0, -12, 9, 0, Rails | Boost, 0), END};
typedef struct {
  const Piece *list;
  const char *name;
} Track;
static const Track tracks[] = {{meadows, "CLOUD MEADOW"}, {canyons, "EMBER CANYON"}, {passes, "AURORA PASS"}, {skyways, "NEON SKYWAY"},
                               {reefs, "CORAL DEEP"}, {forges, "MAGMA FORGE"}, {roads, "STAR ROAD"}, {towers, "CLOCKWORK TOWER"}};
enum { Tracks = sizeof tracks / sizeof *tracks };
static const u8 legs[2][4] = {{0, 1, 4, 7}, {2, 3, 5, 6}}; // the easier ones first
