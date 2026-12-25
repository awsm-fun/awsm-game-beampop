// camera.c — where we look from.
//
// The camera orbits the middle of the arena. How far away it has to be for
// the whole arena to fit is worked out anew in every step from the angle and
// the shape of the window, so nothing is ever cut off, and the player's zoom
// is relative to that.

#include "game/camera.h"

#include <math.h>

#include "game/maths.h"

// How much of the picture the arena may fill, from the middle to each side.
typedef struct framing {
    float side;
    float top;
    float bottom;
} framing;

static constexpr framing PLAY_FRAMING = {0.95f, 0.93f, 0.92f};
// The logo is above, the menu below.
static constexpr framing TITLE_FRAMING = {0.86f, 0.24f, 0.80f};

// The bridge the pole hangs from stands this high above the glass.
static constexpr float GANTRY_HEIGHT = 0.75f;

static constexpr float DEGREE = PI / 180.0f;
static constexpr float PITCH_MIN = 8.0f * DEGREE;
static constexpr float PITCH_MAX = 70.0f * DEGREE;
static constexpr float ZOOM_MIN = 0.55f;
static constexpr float ZOOM_MAX = 1.5f;
static constexpr float ZOOM_STEP = 0.1f;

static constexpr float DRAG_RUN_OUT = 11.0f; // per second: higher stops sooner
static constexpr float GLIDE_TIME = 1.7f;    // from the title to play
static constexpr float FOLLOW = 0.2f;        // of the way with the pole
static constexpr float FOLLOW_CLOSE = 0.75f; // the same when zoomed in

static constexpr float TITLE_PITCH = 14.0f * DEGREE;
static constexpr float TITLE_SWING = 9.0f * DEGREE;

void camera_reset(game_camera *camera) {
    *camera = (game_camera){.zoom = 1.0f, .zoom_goal = 1.0f, .rotation = quat_identity()};
}

void camera_default_view(game_camera *camera, float aspect) {
    // From the front left and low, so that the glass stands tall around the pole.
    // In a tall window more from the side and above, so that the arena's long
    // side runs up the screen instead of across it.
    float tall = clampf((1.35f - aspect) / 0.7f, 0.0f, 1.0f);
    camera->yaw = mixf(-34.0f, -66.0f, tall) * DEGREE;
    camera->pitch = mixf(19.0f, 40.0f, tall) * DEGREE;
    camera->yaw_speed = 0.0f;
    camera->pitch_speed = 0.0f;
    camera->zoom_goal = 1.0f;
    camera->touched = false;
}

void camera_drag(game_camera *camera, float yaw, float pitch, float zoom) {
    // A push that runs out: in the end it has turned by just this much.
    camera->yaw_speed += yaw * DRAG_RUN_OUT;
    camera->pitch_speed += pitch * DRAG_RUN_OUT;
    float farther = expf(ZOOM_STEP * clampf(zoom, -10.0f, 10.0f));
    camera->zoom_goal = clampf(camera->zoom_goal * farther, ZOOM_MIN, ZOOM_MAX);
    camera->touched = camera->touched || yaw != 0.0f || pitch != 0.0f;
}

void camera_shake(game_camera *camera, float amount) {
    camera->tremble = fmaxf(camera->tremble, amount);
}

// ── Fitting the arena ──────────────────────────────────────────────────────

typedef struct camera_axes {
    vec3 right;
    vec3 up;
    vec3 back; // from what we look at to the camera
} camera_axes;

static camera_axes axes_of(float yaw, float pitch) {
    float cy = cosf(yaw);
    float sy = sinf(yaw);
    float cp = cosf(pitch);
    float sp = sinf(pitch);
    return (camera_axes){
        .right = {cy, 0.0f, -sy},
        .up = {-sy * sp, cp, -cy * sp},
        .back = {sy * cp, sp, cy * cp},
    };
}

// How far back, and how far up along the camera's own "up", it has to be for
// all eight corners, bridge included, to stay within the frame. `aim`: what it looks at, from
// the middle of the arena.
static void fit_arena(vec3 arena, vec3 aim, camera_axes axes, float aspect, framing frame,
                      float *distance, float *lift) {
    float tan_v = tanf(CAMERA_FOV * 0.5f);
    float top = frame.top * tan_v;
    float bottom = frame.bottom * tan_v;
    float side = frame.side * tan_v * aspect;
    float need_side = 0.0f;
    float need_top = -INFINITY; // these two with no lift
    float need_bottom = -INFINITY;
    for (int i = 0; i < 8; ++i) {
        vec3 corner = {
            (i & 1) != 0 ? arena.x * 0.5f : arena.x * -0.5f,
            (i & 2) != 0 ? arena.y * 0.5f + GANTRY_HEIGHT : arena.y * -0.5f,
            (i & 4) != 0 ? arena.z * 0.5f : arena.z * -0.5f,
        };
        corner = vec3_sub(corner, aim);
        float nearer = vec3_dot(corner, axes.back);
        float up = vec3_dot(corner, axes.up);
        need_side = fmaxf(need_side, fabsf(vec3_dot(corner, axes.right)) / side + nearer);
        need_top = fmaxf(need_top, up / top + nearer);
        need_bottom = fmaxf(need_bottom, -up / bottom + nearer);
    }
    // Lifting the camera eases the top and tightens the bottom: the least
    // distance is where both need the same.
    float best_lift = (need_top - need_bottom) / (1.0f / top + 1.0f / bottom);
    *distance = fmaxf(need_side, need_top - best_lift / top);
    // If the width asks for more, there is room above and below: share it.
    float lowest = (need_top - *distance) * top;
    float highest = (*distance - need_bottom) * bottom;
    *lift = 0.5f * (lowest + highest);
}

// ── The step ───────────────────────────────────────────────────────────────

// Smooth noise, from a few sines that never line up.
static float tremble_at(float time, float seed) {
    return (sinf(time * 61.0f + seed) + sinf(time * 97.0f + seed * 2.3f) +
            sinf(time * 37.0f + seed * 4.1f)) /
           3.0f;
}

static void turn(game_camera *camera, float dt) {
    // The speed falls off exponentially; this is what that adds up to over
    // the step, so a drag turns by its full angle at any step rate.
    float gone = easing(DRAG_RUN_OUT, dt);
    camera->yaw = wrap_angle(camera->yaw + camera->yaw_speed * gone / DRAG_RUN_OUT);
    camera->pitch += camera->pitch_speed * gone / DRAG_RUN_OUT;
    camera->yaw_speed *= 1.0f - gone;
    camera->pitch_speed *= 1.0f - gone;
    if (camera->pitch < PITCH_MIN || camera->pitch > PITCH_MAX) {
        camera->pitch = clampf(camera->pitch, PITCH_MIN, PITCH_MAX);
        camera->pitch_speed = 0.0f;
    }
    camera->zoom = mixf(camera->zoom, camera->zoom_goal, easing(9.0f, dt));
}

void camera_update(game_state *game, float dt) {
    game_camera *camera = &game->camera;
    bool title = game->phase == GAME_PHASE_TITLE;
    camera->time += dt;
    camera->tremble = fmaxf(0.0f, camera->tremble - 1.8f * dt);
    camera->play = clampf(camera->play + (title ? -dt : dt) / GLIDE_TIME, 0.0f, 1.0f);
    turn(camera, dt);
    vec3 behind = vec3_sub(vec3_flat(game->pole.position), camera->follow);
    camera->follow = vec3_add(camera->follow, vec3_scale(behind, easing(3.5f, dt)));

    float play = camera->play * camera->play * (3.0f - 2.0f * camera->play);
    float swing = TITLE_SWING * sinf(camera->time * 0.28f);
    float yaw = swing + wrap_angle(camera->yaw - swing) * play;
    float pitch = mixf(TITLE_PITCH, camera->pitch, play);
    framing frame = {
        mixf(TITLE_FRAMING.side, PLAY_FRAMING.side, play),
        mixf(TITLE_FRAMING.top, PLAY_FRAMING.top, play),
        mixf(TITLE_FRAMING.bottom, PLAY_FRAMING.bottom, play),
    };
    camera_axes axes = axes_of(yaw, pitch);
    vec3 aim = vec3_scale(camera->follow, FOLLOW * play);
    float distance = 0.0f;
    float lift = 0.0f;
    fit_arena(game->arena, aim, axes, game->aspect, frame, &distance, &lift);

    // Close up there is more to miss: stay with the pole.
    float zoom = mixf(1.0f, camera->zoom, play);
    float close = clampf((1.0f - zoom) / (1.0f - ZOOM_MIN), 0.0f, 1.0f);
    aim = vec3_add(aim, vec3_scale(camera->follow, (FOLLOW_CLOSE - FOLLOW) * close * play));

    vec3 eye = {aim.x, game->arena.y * 0.5f, aim.z};
    eye = vec3_add(eye, vec3_scale(axes.up, lift * zoom));
    eye = vec3_add(eye, vec3_scale(axes.back, distance * zoom));

    float shake = camera->tremble * camera->tremble * game->shake;
    eye = vec3_add(eye, vec3_scale(axes.right, 0.28f * shake * tremble_at(camera->time, 1.0f)));
    eye = vec3_add(eye, vec3_scale(axes.up, 0.28f * shake * tremble_at(camera->time, 5.0f)));
    float roll = 0.012f * shake * tremble_at(camera->time, 9.0f);

    quat turned = quat_from_axis_angle(VEC3_UP, yaw);
    turned = quat_mul(turned, quat_from_axis_angle((vec3){1.0f, 0.0f, 0.0f}, -pitch));
    turned = quat_mul(turned, quat_from_axis_angle((vec3){0.0f, 0.0f, 1.0f}, roll));
    camera->rotation = quat_normalize(turned);
    camera->position = eye;
    camera->look_yaw = yaw;

    // The pole's front looks at the camera.
    vec3 to_eye = vec3_sub(eye, game->pole.position);
    float off = wrap_angle(atan2f(to_eye.x, to_eye.z) - game->pole.yaw);
    game->pole.yaw = wrap_angle(game->pole.yaw + off * easing(8.0f, dt));
}

// ── On screen ──────────────────────────────────────────────────────────────

// `v` turned by the opposite of `q`.
static vec3 rotate_back(quat q, vec3 v) {
    quat inverse = {-q.x, -q.y, -q.z, q.w};
    quat r = quat_mul(quat_mul(inverse, (quat){v.x, v.y, v.z, 0.0f}), q);
    return (vec3){r.x, r.y, r.z};
}

bool camera_project(const game_camera *camera, float aspect, vec3 point, float *x, float *y) {
    vec3 seen = rotate_back(camera->rotation, vec3_sub(point, camera->position));
    float depth = -seen.z; // it looks along its own -Z
    if (depth < 0.01f) {
        return false;
    }
    float tan_v = tanf(CAMERA_FOV * 0.5f);
    *x = seen.x / (depth * tan_v * aspect);
    *y = seen.y / (depth * tan_v);
    return true;
}

void camera_publish(runtime_state *runtime, const game_state *game) {
    runtime_object *object = runtime_get_object(runtime, GAME_OBJ_CAMERA);
    object->position = game->camera.position;
    object->rotation = game->camera.rotation;
    object->size = 1.0f;
}
