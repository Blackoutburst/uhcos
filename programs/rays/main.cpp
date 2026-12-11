// rays: a CPU ray tracer in a window.
// Spheres on a checkerboard with reflection, refraction and soft shadows.
//
// The picture is refined progressively: big blocks first, then every pixel,
// then SAMPLES - 1 more jittered samples per pixel (anti-aliasing + soft
// shadows). Moving the camera starts again from the big blocks.
//
// Drag or arrows: turn around the scene. Wheel: zoom. Escape / close box: quit.
#include <unholy.h>

static const int W = 640;
static const int H = 400;
static const int FIRST_STEP = 8;         // block size of the first pass (power of 2)
static const int SAMPLES = 32;           // per pixel, once refined
static const int MAX_DEPTH = 5;          // reflections / refractions followed
static const unsigned long FRAME_MS = 33;

// ---- math (there is no libm) -------------------------------------------

static const float PI = 3.14159265f;
static const float FAR = 1e30f;
static const float EPSILON = 1e-3f;

static inline float sqrtf(float x) {
    asm("sqrtss %0, %0" : "+x"(x));
    return x;
}

static inline float clamp(float x, float lo, float hi) { return x < lo ? lo : x > hi ? hi : x; }

static float sinf(float x) {
    while (x > PI) x -= 2 * PI;
    while (x < -PI) x += 2 * PI;
    if (x > PI / 2) x = PI - x;          // fold to [-pi/2, pi/2], where the series is accurate
    if (x < -PI / 2) x = -PI - x;
    float x2 = x * x;
    return x * (1 - x2 / 6 * (1 - x2 / 20 * (1 - x2 / 42 * (1 - x2 / 72))));
}

static float cosf(float x) { return sinf(x + PI / 2); }

static inline int floorInt(float x) {
    int i = (int)x;
    return x < (float)i ? i - 1 : i;
}

// xorshift32, in [0, 1)
static unsigned int seed = 0x9E3779B9;
static float randomFloat() {
    seed ^= seed << 13;
    seed ^= seed >> 17;
    seed ^= seed << 5;
    return (float)(seed >> 8) * (1.0f / 16777216.0f);
}

struct Vec {
    float x, y, z;
};

static inline Vec operator+(Vec a, Vec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
static inline Vec operator-(Vec a, Vec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
static inline Vec operator*(Vec a, Vec b) { return {a.x * b.x, a.y * b.y, a.z * b.z}; }
static inline Vec operator*(Vec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
static inline float dot(Vec a, Vec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Vec cross(Vec a, Vec b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
static inline Vec normalize(Vec a) { return a * (1.0f / sqrtf(dot(a, a))); }
static inline Vec mix(Vec a, Vec b, float t) { return a * (1 - t) + b * t; }
static inline Vec reflect(Vec d, Vec n) { return d - n * (2 * dot(d, n)); }

// ---- scene --------------------------------------------------------------

struct Material {
    Vec color;
    float mirror;       // 0 = matte, 1 = perfect mirror
    float shine;        // strength of the highlight
    bool glass;
};

struct Sphere {
    Vec center;
    float radius;
    Material material;
};

static const Sphere spheres[] = {
    {{ 0.0f, 1.00f,  0.0f}, 1.00f, {{0.95f, 0.95f, 0.95f}, 0.85f, 1.0f, false}},   // mirror
    {{-2.1f, 0.80f,  0.6f}, 0.80f, {{0.90f, 0.15f, 0.12f}, 0.10f, 0.8f, false}},   // red
    {{ 1.6f, 0.70f,  1.3f}, 0.70f, {{0.95f, 1.00f, 0.97f}, 0.00f, 1.0f, true }},   // glass
    {{ 2.2f, 0.75f, -1.2f}, 0.75f, {{0.15f, 0.35f, 0.90f}, 0.15f, 0.8f, false}},   // blue
    {{-0.5f, 0.35f,  1.8f}, 0.35f, {{1.00f, 0.70f, 0.15f}, 0.35f, 1.0f, false}},   // gold
    {{-1.5f, 0.50f, -1.8f}, 0.50f, {{0.20f, 0.75f, 0.30f}, 0.05f, 0.5f, false}},   // green
};
static const int SPHERE_COUNT = sizeof(spheres) / sizeof(spheres[0]);

static const Vec LIGHT = {-4.0f, 7.0f, 5.0f};
static const float LIGHT_SIZE = 0.7f;
static const float AMBIENT = 0.22f;
static const float GLASS_INDEX = 1.5f;

// Distance to the sphere along the ray, FAR if missed. `d` is normalized.
static inline float hitSphere(const Sphere& s, Vec o, Vec d) {
    Vec oc = o - s.center;
    float b = dot(oc, d);
    float disc = b * b - dot(oc, oc) + s.radius * s.radius;
    if (disc < 0) return FAR;
    float root = sqrtf(disc);
    if (-b - root > EPSILON) return -b - root;
    if (-b + root > EPSILON) return -b + root;     // the origin is inside
    return FAR;
}

static Vec sky(Vec d) {
    return mix({0.85f, 0.90f, 1.00f}, {0.20f, 0.42f, 0.80f}, sqrtf(clamp(d.y, 0, 1)));
}

// How much of the light arrives: 0 = in the shadow. Glass only dims it.
static float lightThrough(Vec o, Vec d, float distance) {
    float through = 1;
    for (int i = 0; i < SPHERE_COUNT; i++) {
        if (hitSphere(spheres[i], o, d) >= distance) continue;
        if (!spheres[i].material.glass) return 0;
        through *= 0.6f;
    }
    return through;
}

static Vec trace(Vec o, Vec d, Vec light, int depth) {
    float t = FAR;
    int hit = -1;
    for (int i = 0; i < SPHERE_COUNT; i++) {
        float ti = hitSphere(spheres[i], o, d);
        if (ti < t) {
            t = ti;
            hit = i;
        }
    }

    Vec p, n;
    Material m;
    float haze = 0;
    float floorT = d.y < 0 ? -o.y / d.y : FAR;
    if (floorT > EPSILON && floorT < t) {
        t = floorT;
        p = o + d * t;
        n = {0, 1, 0};
        bool odd = (floorInt(p.x) + floorInt(p.z)) & 1;
        m = {odd ? Vec{0.85f, 0.85f, 0.82f} : Vec{0.16f, 0.17f, 0.20f}, 0.12f, 0, false};
        haze = clamp((t - 8) / 32, 0, 1);          // the floor fades into the horizon
        if (haze >= 1) return sky(d);
    } else if (hit >= 0) {
        p = o + d * t;
        n = (p - spheres[hit].center) * (1 / spheres[hit].radius);
        m = spheres[hit].material;
    } else {
        return sky(d);
    }

    bool inside = dot(d, n) > 0;
    if (inside) n = n * -1.0f;
    float facing = -dot(d, n);

    Vec toLight = light - p;
    float distance = sqrtf(dot(toLight, toLight));
    toLight = toLight * (1 / distance);
    float lambert = dot(n, toLight);
    float lit = lambert > 0 && !inside ? lightThrough(p + n * EPSILON, toLight, distance) : 0;

    // Schlick: every surface reflects more at grazing angles.
    float g = clamp(1 - facing, 0, 1);
    float grazing = g * g * g * g * g;

    Vec color;
    if (m.glass) {
        float eta = inside ? GLASS_INDEX : 1 / GLASS_INDEX;
        float k = 1 - eta * eta * (1 - facing * facing);
        if (inside && k > 0) {                     // leaving: the angle outside is the one that counts
            g = clamp(1 - sqrtf(k), 0, 1);
            grazing = g * g * g * g * g;
        }
        float mirror = k > 0 ? 0.04f + 0.96f * grazing : 1;    // k <= 0: total internal reflection
        color = {0, 0, 0};
        if (depth < MAX_DEPTH) {
            if (mirror > 0.02f)
                color = trace(p + n * EPSILON, reflect(d, n), light, depth + 1) * mirror;
            if (k > 0) {
                Vec bent = normalize(d * eta + n * (eta * facing - sqrtf(k)));
                color = color + trace(p - n * EPSILON, bent, light, depth + 1) * m.color * (1 - mirror);
            }
        } else {
            color = sky(d);
        }
    } else {
        color = m.color * (AMBIENT + 0.9f * clamp(lambert, 0, 1) * lit);
        float mirror = m.mirror + (1 - m.mirror) * grazing * 0.5f;
        if (depth < MAX_DEPTH && mirror > 0.02f) {
            Vec seen = trace(p + n * EPSILON, reflect(d, n), light, depth + 1);
            color = mix(color, seen * mix({1, 1, 1}, m.color, m.mirror), mirror);
        }
    }

    if (lit > 0 && m.shine > 0) {
        float s = clamp(dot(reflect(d, n), toLight), 0, 1);
        for (int i = 0; i < 6; i++) s *= s;        // s^64
        color = color + Vec{1, 1, 1} * (s * m.shine * lit);
    }
    return haze > 0 ? mix(color, sky(d), haze) : color;
}

// ---- camera ---------------------------------------------------------------

static float yaw = 0.35f;
static float pitch = 0.30f;
static float zoom = 7.0f;
static Vec eye, forward, right, up;

static void placeCamera() {
    Vec target = {0, 0.7f, 0};
    while (yaw > PI) yaw -= 2 * PI;
    while (yaw < -PI) yaw += 2 * PI;
    pitch = clamp(pitch, 0.03f, 1.45f);            // above the floor, not straight down
    zoom = clamp(zoom, 4.5f, 16);
    eye = target + Vec{sinf(yaw) * cosf(pitch), sinf(pitch), cosf(yaw) * cosf(pitch)} * zoom;
    forward = normalize(target - eye);
    right = normalize(cross(forward, {0, 1, 0}));
    up = cross(right, forward);
}

// Color seen at (x, y) in the window, in pixels.
static Vec look(float x, float y, Vec light) {
    const float scale = 0.9f / H;                  // field of view
    float sx = (x - W * 0.5f) * scale;
    float sy = (H * 0.5f - y) * scale;
    return trace(eye, normalize(forward + right * sx + up * sy), light, 0);
}

// ---- progressive rendering ----------------------------------------------

static Vec* sums;               // per pixel: sum of the samples so far
static unsigned int* canvas;    // what is shown (the window has two buffers that alternate)

static int step = FIRST_STEP;   // block size, 1 = one sample per pixel
static int samples = 0;         // whole samples per pixel done
static int row = 0;             // next row of the current pass

static void restart() {
    step = FIRST_STEP;
    samples = 0;
    row = 0;
}

static inline unsigned int channel(float v) {
    return (unsigned int)(sqrtf(clamp(v, 0, 1)) * 255 + 0.5f);     // sqrt: gamma 2
}

static inline unsigned int pixel(Vec c) {
    return channel(c.x) << 16 | channel(c.y) << 8 | channel(c.z);
}

// First sample: the pixels of `row` on the grid of `step`, each shown as a
// block. Those on the grid of the previous pass are already done.
static void renderBlocks() {
    for (int x = 0; x < W; x += step) {
        if (step < FIRST_STEP && !(x & (2 * step - 1)) && !(row & (2 * step - 1))) continue;
        Vec c = look(x + 0.5f, row + 0.5f, LIGHT);
        sums[row * W + x] = c;
        unsigned int rgb = pixel(c);
        for (int by = row; by < row + step && by < H; by++)
            for (int bx = x; bx < x + step && bx < W; bx++) canvas[by * W + bx] = rgb;
    }
}

// One more sample for every pixel of `row`, at a random place in the pixel
// and toward a random point of the light.
static void refine() {
    float scale = 1.0f / (samples + 1);
    for (int x = 0; x < W; x++) {
        Vec offset = {randomFloat() - 0.5f, randomFloat() - 0.5f, randomFloat() - 0.5f};
        float px = x + randomFloat();
        float py = row + randomFloat();
        Vec& sum = sums[row * W + x];
        sum = sum + look(px, py, LIGHT + offset * (2 * LIGHT_SIZE));
        canvas[row * W + x] = pixel(sum * scale);
    }
}

static void renderRow() {
    if (samples == 0) {
        renderBlocks();
        row += step;
        if (row < H) return;
        if (step > 1) step /= 2;
        else samples = 1;
    } else {
        refine();
        if (++row < H) return;
        samples++;
    }
    row = 0;
}

// ---- window -------------------------------------------------------------

static bool present(unsigned long window) {
    unsigned int* out = windowBuffer(window);
    if (!out) return false;
    for (int i = 0; i < W * H; i++) out[i] = canvas[i];
    swapWindow(window);
    return true;
}

static int mouseX, mouseY;

// Returns false to quit. Sets *moved if the camera changed.
static bool handleEvents(unsigned long window, bool* moved) {
    WindowEvent e;
    while (pollEvent(window, &e)) {
        switch (e.type) {
        case EVENT_CLOSE:
            return false;
        case EVENT_KEY_DOWN:
            if (e.key == KEY_ESCAPE) return false;
            if (e.key == KEY_LEFT) yaw -= 0.1f;
            else if (e.key == KEY_RIGHT) yaw += 0.1f;
            else if (e.key == KEY_UP) pitch += 0.06f;
            else if (e.key == KEY_DOWN) pitch -= 0.06f;
            else break;
            *moved = true;
            break;
        case EVENT_MOUSE_MOVE:
            if (e.buttons & MOUSE_LEFT) {
                yaw -= (e.x - mouseX) * 0.008f;
                pitch += (e.y - mouseY) * 0.008f;
                *moved = true;
            }
            mouseX = e.x;
            mouseY = e.y;
            break;
        case EVENT_MOUSE_DOWN:
            mouseX = e.x;
            mouseY = e.y;
            break;
        case EVENT_WHEEL:
            zoom += e.wheel * 0.5f;
            *moved = true;
            break;
        }
    }
    return true;
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    sums = (Vec*)malloc(W * H * sizeof(Vec));
    canvas = (unsigned int*)malloc(W * H * sizeof(unsigned int));
    if (!sums || !canvas) {
        print("rays: out of memory");
        return 1;
    }
    for (int i = 0; i < W * H; i++) canvas[i] = 0;

    unsigned long window = createWindow("Ray tracer", 120, 90, W, H);
    if (!window) {
        print("rays: cannot create a window");
        return 1;
    }
    print("drag / arrows: turn\nwheel: zoom\nEscape: quit");

    placeCamera();
    bool moved = false;
    bool dirty = false;
    unsigned long shown = 0;

    while (handleEvents(window, &moved)) {
        // Let the first pass finish, or a continuous drag would never show anything.
        if (moved && (samples > 0 || step < FIRST_STEP)) {
            moved = false;
            placeCamera();
            restart();
        }

        bool done = samples >= SAMPLES;
        if (!done) {
            renderRow();
            dirty = true;
        }

        // Not during the first pass: it would show half of the old picture.
        bool firstPass = samples == 0 && step == FIRST_STEP;
        if (dirty && !firstPass && (done || uptime() - shown >= FRAME_MS)) {
            if (!present(window)) break;
            shown = uptime();
            dirty = false;
        }
        if (done) sleep(16);
    }

    destroyWindow(window);
    free(canvas);
    free(sums);
    return 0;
}
