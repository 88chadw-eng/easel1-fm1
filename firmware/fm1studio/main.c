#include "fm1.h"
#include <stdint.h>
#include <math.h>

/* =========================================================
   EASEL-1 PROTOTYPE 0.4
   Buchla-inspired West Coast instrument
   ========================================================= */

#define TAU 6.28318530718f
#define PI 3.14159265359f
#define SR 44100.0f
#define VOICES 8
#define DRUMS 6
#define DELAY_SIZE 4096
#define STEPS 8

#define CREAM  0xFFDF
#define BLUE   0x051F
#define RED    0xE986
#define YELLOW 0xFDC0
#define BLACK  0x0000
#define GREY   0x9CF3
#define PALE   0xEF7B
#define WHITE  0xFFFF

typedef struct {
    int active;
    int gate;
    int note;
    int sequence_voice;
    int ball_voice;
    int noise_voice;
    int auto_release;
    int env_stage;

    float phase_a;
    float phase_b;
    float sub_phase;

    float env;
    float velocity;
    float lpg;
    float filter_state;

    float age;
    float hold_time;
    float release_time;
    float attack_time;
    float decay_time;
    float sustain_level;
} Voice;

typedef struct {
    int active;
    int type;
    float phase;
    float age;
    float velocity;
    float noise_state;
} Drum;

static Voice voices[VOICES];
static Drum drums[DRUMS];

static volatile float cc[6] = {
    0, 0, 0, 63, 0, 63
};

static uint32_t previous_notes = 0;

/* Sound controls */

static float fm_amount = 0.12f;
static float fold_amount = 0.08f;
static float lpg_decay = 0.35f;
static float lpg_response = 0.35f;
static float sub_level = 0.07f;

static int oscillator_wave = 0;
static int ratio_index = 2;
static int preset = 0;
static int adsr_mode = 0;

static const float ratios[8] = {
    0.5f, 0.666667f, 1.0f, 1.5f,
    2.0f, 2.5f, 3.0f, 4.0f
};

/* Presets:
   0 Easel Pluck
   1 Glass Chimes
   2 FM Bells
   3 Classic Analog
   4 Vintage Lead
   5 Soft Pad
   6 Dark Drone
   7 Hauntology
*/

static float function_value = 0.0f;
static float function_attack = 0.003f;
static float function_release = 0.00035f;
static int function_active = 0;
static int function_rising = 0;
static int function_cycle = 0;

/* Sequencer */

static int seq_enabled = 1;
static int seq_running = 1;
static volatile int seq_step = 0;
static int seq_mode = 0;
static int scale_index = 0;
static int record_mode = 0;

static float bpm = 108.0f;
static float seq_counter = 0.0f;
static float seq_step_length = 0.0f;

static int sequence[STEPS] = {
    0, 3, 7, 5, 10, 7, 3, 12
};

/* Per-step composition controls. A rest suppresses the synth voice;
   accent raises velocity; gate is the fraction of an eighth-note step. */
static uint8_t sequence_rest[STEPS] = {0,0,0,0,0,0,0,0};
static uint8_t sequence_accent[STEPS] = {1,0,0,1,0,0,1,0};
static float sequence_gate[STEPS] = {
    0.42f, 0.34f, 0.38f, 0.34f,
    0.42f, 0.34f, 0.38f, 0.48f
};

static const int scales[4][8] = {
    {0, 3, 5, 7, 10, 12, 15, 17},
    {0, 2, 4, 7, 9, 12, 14, 16},
    {0, 2, 3, 5, 7, 9, 10, 12},
    {0, 2, 4, 6, 8, 10, 12, 14}
};

static uint32_t random_seed = 918273u;

/* Effects */

static int fx_on = 0;
static int drone_on = 0;
static int ball_mode = 0; /* 0 = INTERACT, 1 = BALL SOLO */

static float delay_l[DELAY_SIZE];
static float delay_r[DELAY_SIZE];
static uint32_t delay_pos = 0;

/* 1.5: sequence articulation and airborne shimmer reverb */
#define REVERB_SIZE 4096
static float reverb_a[REVERB_SIZE];
static float reverb_b[REVERB_SIZE];
static float reverb_c[REVERB_SIZE];
static float reverb_d[REVERB_SIZE];
static uint32_t reverb_pos = 0;
static float sequence_articulation = 0.55f;
static float throw_mix = 0.0f;
static float throw_hold = 0.0f;
static int throw_active = 0;
static float reverb_phase = 0.0f;

/* Screen state */

static int old_bar[6] = {-1,-1,-1,-1,-1,-1};
static int old_step = -1;
static int old_preset = -1;
static int old_env_mode = -1;
static int old_seq_state = -1;
static int old_scale = -1;
static int old_mode = -1;

static int led_state[FM1_NLED];
static volatile int hit_pending[3] = {0,0,0};

/* Forward declarations */

static void set_led(int id, int level);
static void update_leds(void);

/* =========================================================
   UTILITIES
   ========================================================= */

static float clampf(float x, float lo, float hi)
{
    if (x < lo) return lo;
    if (x > hi) return hi;
    return x;
}

static float note_frequency(int note)
{
    return 440.0f *
        powf(2.0f, ((float)note - 69.0f) / 12.0f);
}

static float random_float(void)
{
    random_seed =
        random_seed * 1664525u + 1013904223u;

    return (float)((random_seed >> 8) & 65535u)
        / 65535.0f;
}

/* Build a coherent eight-step phrase in the selected scale.
   Ball shake can increase the melodic range without losing the phrase. */
static void generate_random_sequence(float variation)
{
    int previous = sequence[0];
    int max_jump = 2 + (int)(clampf(variation, 0.0f, 1.0f) * 5.0f);
    for (int i = 0; i < STEPS; i++) {
        int degree;
        if (i == 0 || random_float() < 0.24f) {
            degree = (int)(random_float() * 5.0f);
        } else {
            int jump = (int)(random_float() * (float)(max_jump * 2 + 1));
            degree = previous + jump - max_jump;
        }
        while (degree < 0) degree += 8;
        degree %= 8;
        sequence[i] = degree;
        sequence_rest[i] = (random_float() < 0.08f) ? 1 : 0;
        sequence_accent[i] = (i == 0 || random_float() < 0.28f) ? 1 : 0;
        sequence_gate[i] = 0.30f + random_float() * 0.28f;
        previous = degree;
    }
}

static float noise(void)
{
    return random_float() * 2.0f - 1.0f;
}

static float wrap_phase(float p)
{
    if (p >= TAU) p -= TAU;
    if (p < 0.0f) p += TAU;
    return p;
}

/* =========================================================
   OSCILLATORS
   ========================================================= */

static float oscillator(float phase, int wave)
{
    float s = sinf(phase);

    if (wave == 0) return s;

    if (wave == 1)
        return (2.0f / PI) * asinf(s);

    if (wave == 2)
        return (phase / PI) - 1.0f;

    if (wave == 3)
        return s >= 0.0f ? 1.0f : -1.0f;

    return s;
}

static float wavefolder(float input, float amount)
{
    float x = input * (1.0f + amount * 13.0f);

    for (int i = 0; i < 5; i++) {
        if (x > 1.0f)
            x = 2.0f - x;
        else if (x < -1.0f)
            x = -2.0f - x;
    }

    return clampf(x, -1.0f, 1.0f);
}

/* =========================================================
   FUNCTION GENERATOR
   ========================================================= */

static void function_trigger(void)
{
    function_value = 0.0f;
    function_active = 1;
    function_rising = 1;
}

static void function_update(void)
{
    if (function_cycle) {
        function_value += function_rising
            ? function_attack : -function_release;

        if (function_value >= 1.0f) {
            function_value = 1.0f;
            function_rising = 0;
        }

        if (function_value <= 0.0f) {
            function_value = 0.0f;
            function_rising = 1;
        }

        return;
    }

    if (!function_active) return;

    if (function_rising) {
        function_value += function_attack;

        if (function_value >= 1.0f) {
            function_value = 1.0f;
            function_rising = 0;
        }
    } else {
        function_value -= function_release;

        if (function_value <= 0.0f) {
            function_value = 0.0f;
            function_active = 0;
        }
    }
}

/* =========================================================
   PRESET PARAMETERS
   ========================================================= */

static float preset_attack(void)
{
    if (preset == 1) return 0.0008f;
    if (preset == 2) return 0.0015f;
    if (preset == 3) return 0.004f;
    if (preset == 4) return 0.008f;
    if (preset == 5) return 0.00025f;
    if (preset == 6) return 0.00012f;
    if (preset == 7) return 0.002f;
    if (preset == 8) return 0.0010f; /* Bongo */
    if (preset == 9) return 0.0030f; /* Harmonic cloud */
    if (preset == 10) return 0.0005f; /* Metallic */
    if (preset == 11) return 0.0015f; /* Folded */
    return 0.0012f;
}

static float preset_release(void)
{
    if (preset == 0) return 0.42f;
    if (preset == 1) return 1.8f;
    if (preset == 2) return 1.25f;
    if (preset == 3) return 0.65f;
    if (preset == 4) return 0.35f;
    if (preset == 5) return 2.8f;
    if (preset == 6) return 5.0f;
    if (preset == 8) return 0.18f;
    if (preset == 9) return 2.2f;
    if (preset == 10) return 1.6f;
    if (preset == 11) return 0.75f;
    if (preset == 12) return 0.22f;
    if (preset == 13) return 0.28f;
    if (preset == 14) return 0.12f;
    return 3.2f;
}

static float preset_fm(void)
{
    if (preset == 0) return 0.12f;
    if (preset == 1) return 0.55f;
    if (preset == 2) return 0.85f;
    if (preset == 3) return 0.05f;
    if (preset == 4) return 0.18f;
    if (preset == 5) return 0.12f;
    if (preset == 6) return 0.25f;
    if (preset == 8) return 0.08f;
    if (preset == 9) return 0.30f;
    if (preset == 10) return 0.95f;
    if (preset == 11) return 0.62f;
    if (preset == 12) return 0.04f;
    if (preset == 13) return 0.32f;
    if (preset == 14) return 0.88f;
    return 0.42f;
}

static float preset_fold(void)
{
    if (preset == 0) return 0.08f;
    if (preset == 1) return 0.10f;
    if (preset == 2) return 0.18f;
    if (preset == 3) return 0.0f;
    if (preset == 4) return 0.04f;
    if (preset == 5) return 0.02f;
    if (preset == 6) return 0.12f;
    if (preset == 8) return 0.02f;
    if (preset == 9) return 0.10f;
    if (preset == 10) return 0.22f;
    if (preset == 11) return 0.34f;
    if (preset == 12) return 0.02f;
    if (preset == 13) return 0.12f;
    if (preset == 14) return 0.26f;
    return 0.22f;
}

static float preset_sub(void)
{
    if (preset == 3) return 0.20f;
    if (preset == 4) return 0.16f;
    if (preset == 5) return 0.10f;
    if (preset == 6) return 0.28f;
    if (preset == 7) return 0.22f;
    if (preset == 8) return 0.03f;
    if (preset == 9) return 0.12f;
    if (preset == 10) return 0.05f;
    if (preset == 11) return 0.08f;
    if (preset == 12) return 0.22f;
    if (preset == 13) return 0.03f;
    if (preset == 14) return 0.0f;
    return 0.07f;
}

/* =========================================================
   BUCHLA-INSPIRED BITMAP FONT
   ========================================================= */

static const uint8_t font[39][7] = {
    {14,17,17,31,17,17,17},
    {30,17,17,30,17,17,30},
    {14,17,16,16,16,17,14},
    {30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31},
    {31,16,16,30,16,16,16},
    {14,17,16,23,17,17,15},
    {17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14},
    {7,2,2,2,18,18,12},
    {17,18,20,24,20,18,17},
    {16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},
    {17,25,21,19,17,17,17},
    {14,17,17,17,17,17,14},
    {30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13},
    {30,17,17,30,20,18,17},
    {15,16,16,14,1,1,30},
    {31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14},
    {17,17,17,17,17,10,4},
    {17,17,17,21,21,21,10},
    {17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},
    {31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},
    {4,12,4,4,4,4,14},
    {14,17,1,2,4,8,31},
    {30,1,1,14,1,1,30},
    {2,6,10,18,31,2,2},
    {31,16,16,30,1,1,30},
    {14,16,16,30,17,17,14},
    {31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14},
    {14,17,17,15,1,1,14},
    {0,0,0,0,0,0,0},
    {0,0,0,31,0,0,0},
    {0,0,0,0,0,12,12}
};

static int font_index(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= '0' && c <= '9') return 26 + c - '0';
    if (c == ' ') return 36;
    if (c == '-') return 37;
    if (c == '.') return 38;

    return 36;
}

static void panel_text(int x, int y,
                       const char *s,
                       uint16_t colour,
                       int scale)
{
    while (*s) {
        int index = font_index(*s++);

        for (int row = 0; row < 7; row++) {
            uint8_t bits = font[index][row];

            for (int col = 0; col < 5; col++) {
                if (bits & (1u << (4 - col))) {
                    fm1_lcd_fill_rect(
                        x + col * scale,
                        y + row * scale,
                        (uint32_t)scale,
                        (uint32_t)scale,
                        colour
                    );
                }
            }
        }

        x += 6 * scale;
    }
}

/* =========================================================
   SCREEN
   ========================================================= */

static void draw_panel_bar(int id, int value)
{
    if (value < 0) value = 0;
    if (value > 127) value = 127;

    if (old_bar[id] == value) return;

    old_bar[id] = value;

    int x = 9 + id * 38;
    int height = value * 25 / 127;

    fm1_lcd_fill_rect(x, 91, 27, 27, PALE);
    fm1_lcd_fill_rect(x, 91, 27, 1, BLACK);
    fm1_lcd_fill_rect(x, 117, 27, 1, BLACK);

    if (height > 0) {
        fm1_lcd_fill_rect(
            x + 2,
            116 - height,
            23,
            (uint32_t)height,
            id == 4 ? RED : BLUE
        );
    }
}

static void draw_panel_step(int step)
{
    if (step == old_step) return;

    if (old_step >= 0) {
        fm1_lcd_fill_rect(
            12 + old_step * 27, 207, 18, 9, PALE
        );

        fm1_lcd_fill_rect(
            12 + old_step * 27, 207, 18, 1, BLACK
        );
    }

    old_step = step;

    fm1_lcd_fill_rect(
        12 + step * 27, 207, 18, 9, RED
    );
}

static void draw_preset_label(void)
{
    static const char *names[15] = {
        "EASEL PLUCK",
        "GLASS CHIMES",
        "FM BELLS",
        "CLASSIC ANALOG",
        "VINTAGE LEAD",
        "SOFT PAD",
        "DARK DRONE",
        "HAUNTOLOGY",
        "BUCHLA BONGO",
        "HARMONICS",
        "METAL CLOUD",
        "RHYTHM METAL",
        "PLAIT KICK",
        "SNARE DUST",
        "METAL HATS"
    };

    if (old_preset == preset) return;

    old_preset = preset;

    fm1_lcd_fill_rect(74, 27, 157, 14, PALE);
    panel_text(76, 30, names[preset], BLUE, 1);
}

static void draw_status(void)
{
    if (old_env_mode != adsr_mode) {
        old_env_mode = adsr_mode;

        fm1_lcd_fill_rect(9, 48, 103, 13, PALE);

        if (adsr_mode)
            panel_text(10, 51, "ENV ADSR", RED, 1);
        else
            panel_text(10, 51, "ENV LPG", BLUE, 1);
    }

    if (old_mode != ball_mode) {
        old_mode = ball_mode;
        fm1_lcd_fill_rect(145, 3, 91, 14, BLUE);
        if (ball_mode)
            panel_text(147, 6, "BALL SOLO", CREAM, 1);
        else
            panel_text(147, 6, "INTERACT", CREAM, 1);
    }

    int running = seq_enabled && seq_running;

    if (old_seq_state != running) {
        old_seq_state = running;

        fm1_lcd_fill_rect(128, 48, 103, 13, PALE);

        if (running)
            panel_text(130, 51, "SEQ RUN", BLUE, 1);
        else
            panel_text(130, 51, "SEQ STOP", RED, 1);
    }

    if (old_scale != scale_index) {
        static const char *scale_names[4] = {
            "MIN PENT",
            "MAJ PENT",
            "DORIAN",
            "WHOLE TONE"
        };

        old_scale = scale_index;

        fm1_lcd_fill_rect(9, 177, 105, 12, CREAM);
        panel_text(10, 179, scale_names[scale_index], BLACK, 1);
    }

    if (old_mode != seq_mode) {
        old_mode = seq_mode;

        fm1_lcd_fill_rect(128, 177, 103, 12, CREAM);

        if (seq_mode)
            panel_text(130, 179, "RANDOM PHRASE", RED, 1);
        else
            panel_text(130, 179, "HYBRID", BLUE, 1);
    }
}

static void draw_screen(void)
{
    fm1_lcd_fill_rect(0, 0, 240, 240, CREAM);

    /* Header */
    fm1_lcd_fill_rect(0, 0, 240, 20, BLUE);
    panel_text(9, 6, "EASEL-1 PROTO 1.5", CREAM, 1);

    fm1_lcd_fill_rect(0, 23, 240, 1, BLACK);

    panel_text(9, 30, "VOICE", BLACK, 1);

    fm1_lcd_fill_rect(70, 25, 162, 18, PALE);
    fm1_lcd_fill_rect(70, 25, 162, 1, BLACK);
    fm1_lcd_fill_rect(70, 42, 162, 1, BLACK);

    /* Status */
    fm1_lcd_fill_rect(8, 46, 224, 17, PALE);
    fm1_lcd_fill_rect(8, 46, 224, 1, BLACK);
    fm1_lcd_fill_rect(8, 62, 224, 1, BLACK);

    /* Ball controls */
    fm1_lcd_fill_rect(0, 68, 240, 17, BLUE);
    panel_text(9, 73, "BALL CONTROL", CREAM, 1);

    panel_text(10, 86, "ATK", BLACK, 1);
    panel_text(48, 86, "NOISE", BLACK, 1);
    panel_text(86, 86, "THROW", BLACK, 1);
    panel_text(124, 86, "FILTER", BLACK, 1);
    panel_text(162, 86, "FOLD", BLACK, 1);
    panel_text(200, 86, "LPG", BLACK, 1);

    for (int i = 0; i < 6; i++) {
        fm1_lcd_fill_rect(
            9 + i * 38, 91, 27, 27, PALE
        );

        fm1_lcd_fill_rect(
            9 + i * 38, 91, 27, 1, BLACK
        );

        fm1_lcd_fill_rect(
            9 + i * 38, 117, 27, 1, BLACK
        );

        old_bar[i] = -1;
    }

    /* Percussion */
    fm1_lcd_fill_rect(0, 126, 240, 17, BLUE);
    panel_text(9, 131, "PERCUSSION", CREAM, 1);

    panel_text(15, 151, "TOM", RED, 1);
    panel_text(88, 151, "WOOD", BLUE, 1);
    panel_text(168, 151, "SHAKE", RED, 1);

    fm1_lcd_fill_rect(12, 164, 49, 8, PALE);
    fm1_lcd_fill_rect(86, 164, 49, 8, PALE);
    fm1_lcd_fill_rect(160, 164, 49, 8, PALE);

    /* Sequence */
    fm1_lcd_fill_rect(0, 191, 240, 15, BLUE);
    panel_text(9, 195, "SEQUENCE", CREAM, 1);

    for (int i = 0; i < STEPS; i++) {
        fm1_lcd_fill_rect(
            12 + i * 27, 207, 18, 9, PALE
        );

        fm1_lcd_fill_rect(
            12 + i * 27, 207, 18, 1, BLACK
        );
    }

    /* Footer */
    fm1_lcd_fill_rect(0, 222, 240, 18, BLUE);
    panel_text(9, 228, "FM1 WEST COAST", CREAM, 1);

    old_step = -1;
    old_preset = -1;
    old_env_mode = -1;
    old_seq_state = -1;
    old_scale = -1;
    old_mode = -1;

    draw_preset_label();
    draw_status();
}

/* =========================================================
   PERCUSSION
   ========================================================= */

/* Internal drum types:
   0 WOOD BLOCK
   1 CLICKY TOM
   2 SHAKER
   3 BOOM KICK
   4 SHAKE: slow, modulated filtered-noise swell

   MIDI:
   Note 0 TAP   -> atmospheric pitched voice
   Note 1 SHAKE -> BOOM KICK with reverb
   Note 2 TWIST -> soft noise shaker
*/

static void drum_trigger(int type, int velocity)
{
    if (type < 0 || type > 4) return;

    int slot = -1;

    for (int i = 0; i < DRUMS; i++) {
        if (!drums[i].active) {
            slot = i;
            break;
        }
    }

    if (slot < 0) slot = 0;

    Drum *d = &drums[slot];

    d->active = 1;
    d->type = type;
    d->phase = 0.0f;
    d->age = 0.0f;
    d->velocity = (float)velocity / 127.0f;
    d->noise_state = 0.0f;

    /* The display has indicators only for types 0-2. Type 3 is the
       Oddball boom and must never index beyond hit_pending[3]. */
    if (type < 3) hit_pending[type] = 1;
}

static float drum_sample(Drum *d,
                         float shaker_brightness,
                         float decay_control)
{
    float sample = 0.0f;
    float env;
    float freq;

    /* WOOD BLOCK */

    if (d->type == 0) {
        freq = 390.0f +
            100.0f * expf(-d->age * 90.0f);

        d->phase = wrap_phase(
            d->phase + TAU * freq / SR
        );

        float decay = 24.0f + decay_control * 35.0f;

        float body = expf(-d->age * decay);
        float click = expf(-d->age * 850.0f);

        sample = sinf(d->phase) * body;
        sample += sinf(d->phase * 2.73f) * body * 0.42f;
        sample += sinf(d->phase * 4.11f) * body * 0.13f;
        sample += noise() * click * 0.20f;
    }

    /* CLICKY HIGH TOM */

    else if (d->type == 1) {
        freq = 205.0f +
            105.0f * expf(-d->age * 45.0f);

        d->phase = wrap_phase(
            d->phase + TAU * freq / SR
        );

        float decay = 12.0f + decay_control * 18.0f;

        float body = expf(-d->age * decay);
        float click = expf(-d->age * 500.0f);

        sample = sinf(d->phase) * body;
        sample += sinf(d->phase * 1.61f) * body * 0.30f;
        sample += noise() * click * 0.32f;
    }

    /* DEEP BOOM: fast downward pitch sweep, solid low body and a
       short beater transient. The ball-layer send gives it a large tail. */
    else if (d->type == 3) {
        float start_freq = 118.0f;
        freq = 43.0f + start_freq * expf(-d->age * 24.0f);
        d->phase = wrap_phase(d->phase + TAU * freq / SR);
        float body = expf(-d->age * (0.38f + decay_control * 0.18f));
        float thump = sinf(d->phase) * body;
        thump += sinf(d->phase * 2.02f) * body * 0.22f;
        thump += noise() * expf(-d->age * 105.0f) * 0.12f;
        sample = thump;
    }

    /* SHAKE GESTURE: a slow, atmospheric filtered-noise swell.
       This is deliberately softer at the front than a conventional
       shaker. Twist modulation opens the noise colour gradually. */
    else if (d->type == 4) {
        float brightness = 0.18f + shaker_brightness * 0.72f;
        float raw = noise();
        float smoothing = 0.012f + brightness * 0.075f;
        d->noise_state += (raw - d->noise_state) * smoothing;
        float low_noise = d->noise_state;
        float airy_noise = raw - low_noise;
        float attack = 1.0f - expf(-d->age * 0.52f);
        /* A smooth exponential fade avoids the impression of a gate
           suddenly closing, while receding sooner than the earlier swell. */
        float tail = expf(-d->age * 0.48f);
        env = attack * tail;
        sample = (low_noise * (0.72f - brightness * 0.18f) +
                  airy_noise * (0.16f + brightness * 0.62f)) * env;
        d->phase = wrap_phase(d->phase +
            TAU * (180.0f + brightness * 1100.0f) / SR);
        sample += sinf(d->phase) * env * 0.045f;
    }

    /* NOISY SHAKER / RAIN */

    else {
        float brightness =
            0.25f + shaker_brightness * 0.70f;

        float raw = noise();

        d->noise_state +=
            (raw - d->noise_state) *
            (0.08f + brightness * 0.35f);

        /* Slow swell, then a long drifting decay: more like a sheet of
           rain building and receding than a sharp shaker transient. */
        float attack = 1.0f - expf(-d->age * 0.68f);
        env = attack * expf(
            -d->age * (0.72f + decay_control * 0.18f)
        );

        sample = (raw - d->noise_state) * env;
        sample += raw * env * 0.25f;

        d->phase = wrap_phase(
            d->phase +
            TAU * (2500.0f + brightness * 2500.0f) / SR
        );

        sample += sinf(d->phase) * env * 0.08f;
    }

    d->age += 1.0f / SR;

    /* The Oddball shake/wood knock should sit behind the tonal gestures,
       not jump out as a dry transient. */
    float drum_level = (d->type == 0) ? 0.27f :
                       (d->type == 3) ? 0.20f :
                       (d->type == 4) ? 0.19f : 0.72f;
    sample *= d->velocity * drum_level;

    if (d->age > 8.0f)
        d->active = 0;

    return sample;
}

/* =========================================================
   VOICES AND ENVELOPES
   ========================================================= */

static void release_sequence_voices(void)
{
    for (int i = 0; i < VOICES; i++) {
        if (voices[i].active &&
            voices[i].sequence_voice) {
            voices[i].gate = 0;
            voices[i].auto_release = 0;
        }
    }
}

static int note_on(int note,
                   int velocity,
                   int is_sequence)
{
    int slot = -1;

    for (int i = 0; i < VOICES; i++) {
        if (voices[i].active &&
            voices[i].note == note &&
            voices[i].sequence_voice == is_sequence &&
            !voices[i].ball_voice) {
            slot = i;
            break;
        }
    }

    if (slot < 0) {
        for (int i = 0; i < VOICES; i++) {
            if (!voices[i].active) {
                slot = i;
                break;
            }
        }
    }

    if (slot < 0) {
        float quietest = 999.0f;

        for (int i = 0; i < VOICES; i++) {
            if (voices[i].env < quietest) {
                quietest = voices[i].env;
                slot = i;
            }
        }
    }

    Voice *v = &voices[slot];

    v->active = 1;
    v->gate = 1;
    v->note = note;
    v->sequence_voice = is_sequence;
    v->ball_voice = 0;
    v->noise_voice = 0;

    v->phase_a = 0.0f;
    v->phase_b = 0.0f;
    v->sub_phase = 0.0f;

    v->env = 0.0f;
    v->velocity = (float)velocity / 127.0f;
    v->lpg = 0.0f;
    v->filter_state = 0.0f;
    v->age = 0.0f;

    v->auto_release = is_sequence || preset <= 2 || preset == 8 || preset >= 12;
    v->env_stage = 0;

    v->hold_time = (preset == 8) ? 0.14f :
                   ((preset >= 12) ? 0.055f :
                   ((preset <= 2) ? 0.025f : 0.08f));

    if (is_sequence) {
        float a = sequence_articulation;
        /* Smooth, expressive sequence notes in BOTH envelope modes. */
        v->attack_time = 0.008f + a * 0.22f;
        v->decay_time = 0.15f + a * 2.50f;
        v->sustain_level = 0.20f + a * 0.70f;
        v->hold_time = 0.10f + a * 0.75f;
        v->release_time = 0.18f + a * 4.00f;
    } else {
        /* Keyboard envelope settings remain as in 1.4. */
        v->release_time = preset_release();
        v->attack_time = preset_attack();
        v->decay_time = preset_release() * 0.35f;
        v->sustain_level = 0.65f;
    }

    function_trigger();
    return slot;
}

static void note_off(int note)
{
    for (int i = 0; i < VOICES; i++) {
        if (voices[i].active &&
            voices[i].note == note &&
            !voices[i].sequence_voice) {
            voices[i].gate = 0;
        }
    }
}

/* Oddball gestures create a complementary third musical layer.
   These are independent of the sequencer and keyboard voices. */
static int gesture_voice(int note, int velocity,
                          float attack, float hold,
                          float release, float level)
{
    int slot = note_on(note, velocity, 0);
    if (slot < 0 || slot >= VOICES) return -1;

    /* Configure the exact newly allocated voice. Repeated ball notes
       must overlap rather than accidentally resetting an older note. */
    Voice *v = &voices[slot];
    v->ball_voice = 1;
    v->auto_release = 1;
    v->gate = 1;
    v->attack_time = attack;
    v->hold_time = hold;
    v->decay_time = release * 0.35f;
    v->sustain_level = level;
    v->release_time = release;
    v->env = 0.0f;
    v->lpg = 0.0f;
    return slot;
}

/* =========================================================
   SCALE AND SEQUENCER
   ========================================================= */

static int scale_note(int degree)
{
    int octave = degree / 8;
    int index = degree % 8;

    if (index < 0) {
        index += 8;
        octave--;
    }

    return 53 + scales[scale_index][index] + octave * 12;
}

static void play_sequence_note(int note, int velocity)
{
    /*
       The sequencer is deliberately monophonic. Kill the previous
       sequencer voice at the new step so long release tails cannot
       smear the rhythm. Keyboard voices are left untouched.
    */
    for (int i = 0; i < VOICES; i++) {
        if (voices[i].active && voices[i].sequence_voice)
            voices[i].active = 0;
    }

    note_on(note, velocity, 1);

    for (int i = 0; i < VOICES; i++) {
        Voice *v = &voices[i];
        if (v->active && v->sequence_voice && v->note == note) {
            float a = sequence_articulation;

            v->attack_time = preset_attack();
            v->decay_time = 0.08f + a * 0.24f;
            v->sustain_level = 0.06f + a * 0.22f;
            v->hold_time = 0.035f + a * 0.12f;
            v->release_time = 0.055f + a * 0.15f;

            if (preset == 8) {
                v->attack_time = 0.0010f;
                v->hold_time = 0.045f + a * 0.07f;
                v->decay_time = 0.07f + a * 0.12f;
                v->sustain_level = 0.035f;
                v->release_time = 0.065f + a * 0.10f;
            }

            if (preset >= 12) {
                v->hold_time = 0.025f + a * 0.07f;
                v->release_time = 0.045f + a * 0.08f;
                v->sustain_level = 0.025f;
            }
            break;
        }
    }
}

static void play_sequence_step(void)
{
    /* Always silence the previous sequencer voice, including on rests.
       Keyboard voices are deliberately unaffected. */
    for (int i = 0; i < VOICES; i++) {
        if (voices[i].active && voices[i].sequence_voice)
            voices[i].active = 0;
    }

    if (sequence_rest[seq_step])
        return;

    int note = scale_note(sequence[seq_step]);
    int velocity = sequence_accent[seq_step] ? 127 : 88;
    play_sequence_note(note, velocity);

    /* Gate duration is independent of the envelope release tail. */
    float step_seconds = 60.0f / bpm / 2.0f;
    float gate = clampf(sequence_gate[seq_step], 0.08f, 0.92f);

    for (int i = 0; i < VOICES; i++) {
        Voice *v = &voices[i];
        if (v->active && v->sequence_voice && v->note == note) {
            v->hold_time = step_seconds * gate;
            break;
        }
    }
}

static void advance_sequence_from_ball(void)
{
    if (!seq_enabled) return;

    seq_step++;

    if (seq_step >= STEPS)
        seq_step = 0;

    play_sequence_step();
    seq_counter = 0.0f;
}

static void sequence_update(void)
{
    if (!seq_enabled || !seq_running) return;

    seq_step_length = SR * 60.0f / bpm / 2.0f;

    seq_counter += 1.0f;

    if (seq_counter >= seq_step_length) {
        seq_counter -= seq_step_length;

        seq_step++;

        if (seq_step >= STEPS)
            seq_step = 0;

        play_sequence_step();
    }
}

/* =========================================================
   MIDI INPUT
   ========================================================= */

static void process_midi(void)
{
    uint32_t packet;

    while (fm1_midi_take(&packet)) {
        uint32_t status = FM1_MIDI_STATUS(packet);
        uint32_t d1 = FM1_MIDI_DATA1(packet);
        uint32_t d2 = FM1_MIDI_DATA2(packet);

        int type = (int)(status & 0xF0);
        int channel = (int)(status & 0x0F);

        if (channel != 0) continue;

        if (type == 0xB0) {
            if (d1 < 6)
                cc[d1] = (float)d2;
        }

        else if (type == 0x90 && d2 > 0) {
            /* Three distinct Oddball gestures. TAP remains the known-good
               atmospheric voice. SHAKE and TWIST use the percussion engine,
               avoiding the fragile noise-only synth-voice path. */
            if (d1 == 0) {
                int ball_note = scale_note(sequence[seq_step]) + 12;
                gesture_voice(ball_note, (int)d2,
                              0.0012f, 0.30f, 5.4f, 0.48f);
            } else if (d1 == 1) {
                drum_trigger(4, (int)d2); /* slow, modulated atmospheric noise swell */
            } else if (d1 == 2) {
                drum_trigger(2, (int)d2); /* soft noise shaker */
            }
        }
    }
}

/* =========================================================
   KEYBOARD
   ========================================================= */

static void process_keys(void)
{
    uint32_t current = fm1_in.notes;

    for (int i = 0; i < 27; i++) {
        uint32_t mask = 1u << i;

        int was_down = (previous_notes & mask) != 0;
        int is_down = (current & mask) != 0;

        int note = 53 + i;

        if (is_down && !was_down) {
            note_on(note, 100, 0);

            if (record_mode) {
                sequence[seq_step] = i % 8;
                sequence_rest[seq_step] = 0;
                sequence_accent[seq_step] = 1;

                seq_step++;

                if (seq_step >= STEPS)
                    seq_step = 0;
            }
        }

        if (!is_down && was_down)
            note_off(note);

        if (is_down != was_down) {
            set_led(FM1_KEY_NOTE0 + i,
                is_down ? FM1_LED_ON : FM1_LED_OFF);
        }
    }

    previous_notes = current;
}

/* =========================================================
   LEDS
   ========================================================= */

static void set_led(int id, int level)
{
    if (id < 0 || id >= (int)FM1_NLED) return;

    if (led_state[id] != level) {
        led_state[id] = level;
        fm1_led_level((uint32_t)id, level);
    }
}

static void update_leds(void)
{
    set_led(FM1_BTN_FX,
        fx_on ? FM1_LED_ON : FM1_LED_GLOW);

    set_led(FM1_BTN_LFO,
        function_cycle ? FM1_LED_ON : FM1_LED_GLOW);

    set_led(FM1_BTN_ENV,
        adsr_mode ? FM1_LED_ON : FM1_LED_GLOW);

    set_led(FM1_BTN_GLO,
        drone_on ? FM1_LED_ON : FM1_LED_GLOW);

    set_led(FM1_BTN_SEQ,
        seq_enabled ? FM1_LED_ON : FM1_LED_GLOW);

    set_led(FM1_BTN_PLAY,
        seq_running ? FM1_LED_ON : FM1_LED_GLOW);

    set_led(FM1_LED_PLAY_RED, FM1_LED_OFF);

    set_led(FM1_BTN_ARP,
        seq_mode ? FM1_LED_ON : FM1_LED_GLOW);

    set_led(FM1_BTN_SCL, FM1_LED_GLOW);

    set_led(FM1_BTN_REC,
        record_mode ? FM1_LED_ON : FM1_LED_GLOW);

    set_led(FM1_BTN_OCT_DOWN, FM1_LED_OFF);
    set_led(FM1_BTN_OCT_UP, FM1_LED_OFF);
    set_led(FM1_BTN_EDIT, FM1_LED_OFF);
    set_led(FM1_BTN_HOME, FM1_LED_OFF);
    set_led(FM1_BTN_SAVE, FM1_LED_OFF);
}

/* =========================================================
   ENCODERS
   ========================================================= */

static void process_encoders(void)
{
    int32_t select = fm1_enc_take(FM1_ENC_SELECT);
    int32_t algorithm = fm1_enc_take(FM1_ENC_ALGORITHM);

    int32_t k1 = fm1_enc_take(FM1_ENC_KNOB1);
    int32_t k2 = fm1_enc_take(FM1_ENC_KNOB2);
    int32_t k3 = fm1_enc_take(FM1_ENC_KNOB3);
    int32_t k4 = fm1_enc_take(FM1_ENC_KNOB4);

    int32_t presets = fm1_enc_take(FM1_ENC_PRESETS);

    if (algorithm != 0) {
        ratio_index += (int)algorithm;

        while (ratio_index < 0)
            ratio_index += 8;

        ratio_index %= 8;
    }

    fm_amount += (float)k1 * 0.025f;
    fold_amount += (float)k2 * 0.12f;
    sequence_articulation += (float)k3 * 0.025f;
    lpg_response += (float)k4 * 0.025f;

    fm_amount = clampf(fm_amount, 0.0f, 1.0f);
    fold_amount = clampf(fold_amount, 0.0f, 1.5f);
    sequence_articulation =
        clampf(sequence_articulation, 0.0f, 1.0f);
    lpg_response = clampf(lpg_response, 0.0f, 1.0f);

    if (presets != 0) {
        preset += (int)presets;

        while (preset < 0)
            preset += 15;

        preset %= 15;

        fm_amount = preset_fm();
        fold_amount = preset_fold();
        sub_level = preset_sub();

        for (int i = 0; i < VOICES; i++) {
            if (voices[i].active)
                voices[i].release_time = preset_release();
        }
    }

    if (select != 0) {
        sub_level += (float)select * 0.025f;
        sub_level = clampf(sub_level, 0.0f, 0.8f);
    }
}

/* =========================================================
   BUTTONS
   ========================================================= */

static void process_buttons(void)
{
    uint32_t released = 0;
    uint32_t pressed = fm1_input_edges(&released);

    (void)released;

    if (pressed & (1u << FM1_BTN_FX))
        fx_on = !fx_on;

    if (pressed & (1u << FM1_BTN_LFO)) {
        function_cycle = !function_cycle;

        if (function_cycle)
            function_value = 0.0f;
    }

    if (pressed & (1u << FM1_BTN_ENV))
        adsr_mode = !adsr_mode;

    if (pressed & (1u << FM1_BTN_GLO)) {
        ball_mode = !ball_mode;
        old_mode = -1;
        for (int r = 0; r < REVERB_SIZE; r++) {
            reverb_a[r] = 0.0f;
            reverb_b[r] = 0.0f;
            reverb_c[r] = 0.0f;
            reverb_d[r] = 0.0f;
        }
        throw_mix = 0.0f;
        throw_hold = 0.0f;
        throw_active = 0;
    }

    if (pressed & (1u << FM1_BTN_SEQ)) {
        seq_enabled = !seq_enabled;
        seq_counter = 0.0f;

        if (!seq_enabled)
            release_sequence_voices();
    }

    if (pressed & (1u << FM1_BTN_PLAY)) {
        seq_running = !seq_running;
        seq_counter = 0.0f;

        if (!seq_running)
            release_sequence_voices();
    }

    if (pressed & (1u << FM1_BTN_ARP)) {
        seq_mode = !seq_mode;
        if (seq_mode) {
            generate_random_sequence(0.45f);
            seq_enabled = 1;
            seq_running = 1;
            seq_step = 0;
            seq_counter = 0.0f;
            play_sequence_step();
        }
    }

    if (pressed & (1u << FM1_BTN_SCL)) {
        scale_index++;

        if (scale_index >= 4)
            scale_index = 0;
    }

    if (pressed & (1u << FM1_BTN_REC))
        record_mode = !record_mode;

    update_leds();
}

/* =========================================================
   SETUP
   ========================================================= */

void setup(void)
{
    for (int i = 0; i < FM1_NLED; i++)
        led_state[i] = -1;

    for (int i = 0; i < VOICES; i++)
        voices[i].active = 0;

    for (int i = 0; i < DRUMS; i++)
        drums[i].active = 0;

    for (int i = 0; i < DELAY_SIZE; i++) {
        delay_l[i] = 0.0f;
        delay_r[i] = 0.0f;
    }

    for (int i = 0; i < REVERB_SIZE; i++) {
        reverb_a[i] = 0.0f;
        reverb_b[i] = 0.0f;
        reverb_c[i] = 0.0f;
        reverb_d[i] = 0.0f;
    }

    reverb_pos = 0;
    throw_mix = 0.0f;
    throw_hold = 0.0f;
    throw_active = 0;
    sequence_articulation = 0.55f;

    preset = 0;

    fm_amount = preset_fm();
    fold_amount = preset_fold();
    sub_level = preset_sub();

    seq_enabled = 1;
    seq_running = 1;
    seq_mode = 0;
    seq_step = 0;
    seq_counter = 0.0f;
    for (int i = 0; i < STEPS; i++) {
        sequence_rest[i] = 0;
        sequence_accent[i] = (i == 0 || i == 3 || i == 6) ? 1 : 0;
        sequence_gate[i] = 0.34f + (i % 3) * 0.04f;
    }
    generate_random_sequence(0.35f);

    adsr_mode = 0;
    drone_on = 0;
    ball_mode = 0;
    old_mode = -1;

    fm1_led_dim_low(0);

    draw_screen();
    update_leds();
}

/* =========================================================
   AUDIO ENGINE
   ========================================================= */

void audio(int32_t *out, int frames)
{
    /*
       Ball modulation:
       CC0 shake      -> attack emphasis
       CC1 twist      -> noise/shaker brightness
       CC2 throw      -> airborne shimmer reverb
       CC3 tilt       -> filter cutoff
       CC4 roll       -> wavefold amount
       CC5 vertical   -> LPG opening

       No direct ball pitch modulation.
    */

    float shake = cc[0] / 127.0f;
    float twist = cc[1] / 127.0f;
    float throwing = cc[2] / 127.0f;
    float tilt = cc[3] / 127.0f;
    float roll = cc[4] / 127.0f;
    float vertical = cc[5] / 127.0f;

    /* Smoothed ball values reduce abrupt changes. */
    static float smooth_shake = 0.0f;
    static float smooth_twist = 0.0f;
    static float smooth_tilt = 0.5f;
    static float smooth_roll = 0.0f;
    static float smooth_vertical = 0.5f;

    float ratio = ratios[ratio_index];

    for (int i = 0; i < frames; i++) {
        float left = 0.0f;
        float right = 0.0f;
        float ball_send = 0.0f;

        smooth_shake += (shake - smooth_shake) * 0.003f;
        smooth_twist += (twist - smooth_twist) * 0.003f;
        smooth_tilt += (tilt - smooth_tilt) * 0.003f;
        smooth_roll += (roll - smooth_roll) * 0.003f;
        smooth_vertical +=
            (vertical - smooth_vertical) * 0.003f;

        function_update();
        sequence_update();

        float attack_control =
            1.0f + smooth_shake * 2.5f;

        /* CC2 has a deliberately low threshold: Oddball's throw
           gesture did not use the full MIDI controller range. */
        if (throwing > 0.18f) {
            throw_active = 1;
            throw_hold = 0.18f;
        } else if (throw_active) {
            if (throw_hold > 0.0f)
                throw_hold -= 1.0f / SR;
            else if (throwing < 0.08f)
                throw_active = 0;
        }

        float decay_control = 0.0f;

        float filter_control =
            0.08f + smooth_tilt * 0.72f;

        float fold_control =
            fold_amount + smooth_roll * 1.25f;

        float lpg_control =
            (0.15f + smooth_vertical * 0.85f) *
            (0.25f + lpg_response * 1.5f);
        lpg_control = clampf(lpg_control, 0.05f, 1.0f);

        float noise_mod =
            smooth_twist * 0.12f;

        float function_mod = function_value;

        for (int v = 0; v < VOICES; v++) {
            Voice *voice = &voices[v];

            if (!voice->active) continue;

            int ball_mod_target =
                (ball_mode == 0 &&
                 (voice->sequence_voice || voice->ball_voice)) ||
                (ball_mode == 1 && voice->ball_voice);

            if (voice->noise_voice) ball_mod_target = 0;

            float v_shake = ball_mod_target ? smooth_shake : 0.0f;
            float v_twist = ball_mod_target ? smooth_twist : 0.0f;
            float v_tilt = ball_mod_target ? smooth_tilt : 0.5f;
            float v_roll = ball_mod_target ? smooth_roll : 0.0f;
            float v_vertical = ball_mod_target ? smooth_vertical : 0.5f;

            float v_attack_control = 1.0f + v_shake * 2.5f;
            float v_filter_control = 0.08f + v_tilt * 0.72f;
            float v_fold_control = fold_amount + v_roll * 1.25f;
            float v_lpg_control = (0.15f + v_vertical * 0.85f) *
                                  (0.25f + lpg_response * 1.5f);
            v_lpg_control = clampf(v_lpg_control, 0.05f, 1.0f);
            float v_noise_mod = v_twist * 0.12f;

            float base_freq = note_frequency(voice->note);

            float freq_a = base_freq;
            float freq_b = freq_a * ratio;

            /* Bongo: a fast downward pitch sweep and an inharmonic
               resonator give a hollow, struck-wood character. */
            if (preset == 8) {
                float pitch_drop = 1.0f +
                    (1.55f + v_shake * 2.0f) *
                    expf(-voice->age * (20.0f + v_twist * 45.0f));
                freq_a = base_freq * pitch_drop;
                freq_b = base_freq * 2.76f *
                    (1.0f + 0.42f * expf(-voice->age * 16.0f));
            } else if (preset == 10 || preset == 14) {
                freq_b = base_freq * 2.71f;
            } else if (preset == 12) {
                freq_a = base_freq * (1.0f + 2.2f *
                    expf(-voice->age * 28.0f));
                freq_b = base_freq * 0.5f;
            } else if (preset == 13) {
                freq_b = base_freq * 3.17f;
            }

            voice->phase_b = wrap_phase(
                voice->phase_b + TAU * freq_b / SR
            );

            float osc_b = oscillator(voice->phase_b, 0);

            float phase_mod =
                osc_b * fm_amount * 2.5f;

            /* Ball-triggered voices are free-running: do not impose the
               sequencer-clocked function-generator pulse on their pitch. */
            if (!voice->ball_voice)
                phase_mod += osc_b * function_mod * 1.0f;

            if (preset == 10)
                phase_mod += osc_b * 2.2f;

            voice->phase_a = wrap_phase(
                voice->phase_a + TAU * freq_a / SR
            );

            float osc_a = oscillator(
                voice->phase_a + phase_mod,
                oscillator_wave
            );

            float folded = wavefolder(
                osc_a + osc_b * 0.15f,
                v_fold_control
            );

            if (preset == 9) {
                /* Additive/harmonic model: bright partial stack. */
                folded = osc_a * 0.58f
                       + sinf(voice->phase_a * 2.0f) * 0.25f
                       + sinf(voice->phase_a * 3.0f) * 0.13f
                       + sinf(voice->phase_a * 4.0f) * 0.08f;
            } else if (preset == 11) {
                /* Aggressive wavefolder voice with a little edge noise. */
                folded = wavefolder(
                    osc_a * 0.85f + osc_b * 0.30f,
                    v_fold_control + 0.25f
                ) + noise() * 0.025f;
            } else if (preset == 8) {
                /* Hollow bongo body; fold and ball gestures now shape it. */
                float body = sinf(voice->phase_a + phase_mod) * 0.72f;
                body += sinf(voice->phase_b) * 0.24f;
                body += sinf(voice->phase_a * 1.53f) * 0.12f;
                body += noise() * expf(-voice->age *
                    (150.0f + v_twist * 500.0f)) *
                    (0.035f + v_twist * 0.16f);
                folded = wavefolder(body, v_fold_control * 0.72f);
            } else if (preset == 11) {
                /* Rhythmic metallic resonator with moving inharmonic modes. */
                float metal = sinf(voice->phase_a);
                metal += sinf(voice->phase_b * 1.4142f) * 0.34f;
                metal += sinf(voice->phase_b * 1.732f) * 0.25f;
                metal += sinf(voice->phase_b * 2.236f) * 0.16f;
                folded = metal * 0.62f + noise() *
                    expf(-voice->age * 65.0f) * 0.08f;
            } else if (preset == 12) {
                /* Plaits-inspired synthetic kick: swept sine plus body. */
                float kick_env = expf(-voice->age * 13.0f);
                folded = sinf(voice->phase_a + phase_mod) * 0.92f;
                folded += sinf(voice->phase_b) * 0.16f * kick_env;
                folded *= 0.55f + kick_env * 0.45f;
            } else if (preset == 13) {
                /* Snare-dust: tuned membrane, filtered noise and snap. */
                float snap = expf(-voice->age * 95.0f);
                float body = expf(-voice->age * 11.0f);
                folded = sinf(voice->phase_a) * body * 0.48f;
                folded += sinf(voice->phase_b * 1.31f) * body * 0.18f;
                folded += noise() * (snap * 0.34f + body * 0.10f);
            } else if (preset == 14) {
                /* Metallic hats/claves: clustered inharmonic partials. */
                float metal = sinf(voice->phase_a * 1.0f);
                metal += sinf(voice->phase_b * 1.4142f) * 0.42f;
                metal += sinf(voice->phase_b * 1.618f) * 0.31f;
                metal += sinf(voice->phase_b * 2.414f) * 0.22f;
                metal += sinf(voice->phase_b * 3.141f) * 0.14f;
                float hat_env = expf(-voice->age * 32.0f);
                folded = metal * 0.34f + noise() * 0.30f;
                folded *= hat_env;
            }

            /* TWIST uses a gentle, unpitched white-noise voice. It bypasses
               oscillator, folding and gesture modulation; its envelope remains
               the same slow atmospheric gesture envelope. */
            if (voice->noise_voice)
                folded = noise() * 0.16f;

            /* Keep the fold encoder audible on every sound model,
               including presets with dedicated additive/metal/drum voices. */
            {
                float extra_fold = wavefolder(folded, v_fold_control);
                float fold_blend = clampf(fold_amount * 0.55f, 0.0f, 0.75f);
                folded = folded * (1.0f - fold_blend)
                       + extra_fold * fold_blend;
            }

            voice->sub_phase = wrap_phase(
                voice->sub_phase +
                TAU * base_freq * 0.5f / SR
            );

            float sub = voice->noise_voice ? 0.0f :
                sinf(voice->sub_phase) * sub_level;

            float signal = folded + sub;
            if (!voice->noise_voice)
                signal += noise() * v_noise_mod;

            voice->age += 1.0f / SR;

            float attack_seconds =
                voice->attack_time / v_attack_control;

            if (attack_seconds < 0.002f)
                attack_seconds = 0.002f;

            if (voice->auto_release &&
                voice->gate &&
                voice->age >= voice->hold_time) {
                voice->gate = 0;
            }

            if (voice->sequence_voice) {
                /* Sequence ADSR/LPG contour: attack, decay, sustain,
                   then a long release. K3 changes the whole contour. */
                if (!voice->gate)
                    voice->env_stage = 3;

                if (voice->env_stage == 0) {
                    voice->env += 1.0f /
                        (SR * attack_seconds);
                    if (voice->env >= 1.0f) {
                        voice->env = 1.0f;
                        voice->env_stage = 1;
                    }
                }

                if (voice->env_stage == 1) {
                    float ds = voice->decay_time;
                    if (ds < 0.03f) ds = 0.03f;
                    voice->env -=
                        (1.0f - voice->sustain_level) /
                        (SR * ds);
                    if (voice->env <= voice->sustain_level) {
                        voice->env = voice->sustain_level;
                        voice->env_stage = 2;
                    }
                }

                if (voice->env_stage == 2) {
                    voice->env = voice->sustain_level;
                }

                if (voice->env_stage == 3) {
                    float rs = voice->release_time;
                    if (drone_on) rs *= 3.0f;
                    if (rs < 0.06f) rs = 0.06f;
                    float coeff = expf(-1.0f / (SR * rs));
                    voice->env *= coeff;
                }

                /* LPG opening follows the contour in LPG mode;
                   ADSR mode bypasses it in the final amplitude. */
                if (!adsr_mode) {
                    /* Linear LPG opening: the previous proportional
                       increment was far too small at audio sample rate,
                       leaving sequenced notes almost silent. */
                    if (voice->gate) {
                        voice->lpg +=
                            (v_lpg_control - voice->lpg) *
                            clampf(1.0f / (SR * attack_seconds),
                                   0.0f, 1.0f);
                        if (voice->lpg > 1.0f)
                            voice->lpg = 1.0f;
                    } else {
                        float rs = voice->release_time;
                        if (rs < 0.06f) rs = 0.06f;
                        float rate = expf(-1.0f / (SR * rs));
                        voice->lpg *= rate;
                    }
                } else {
                    voice->lpg = 1.0f;
                }
            } else if (!adsr_mode) {
                /* WEST COAST LPG (keyboard behaviour unchanged) */

                if (voice->gate) {
                    voice->env +=
                        1.0f / (SR * attack_seconds);

                    voice->lpg +=
                        v_lpg_control /
                        (SR * attack_seconds);

                    if (voice->env > 1.0f)
                        voice->env = 1.0f;

                    if (voice->lpg > 1.0f)
                        voice->lpg = 1.0f;
                } else {
                    float release_seconds =
                        voice->release_time *
                        (1.0f + decay_control * 3.0f);

                    release_seconds /=
                        (1.0f + v_shake * 2.0f);

                    if (drone_on)
                        release_seconds *= 3.0f;

                    if (release_seconds < 0.06f)
                        release_seconds = 0.06f;

                    float coefficient = expf(
                        -1.0f / (SR * release_seconds)
                    );

                    voice->env *= coefficient;
                    voice->lpg *= coefficient;
                }
            } else {
                /* TRADITIONAL ADSR */

                if (voice->gate) {
                    if (voice->env < 1.0f) {
                        voice->env +=
                            1.0f / (SR * attack_seconds);

                        if (voice->env > 1.0f)
                            voice->env = 1.0f;
                    } else {
                        float decay_seconds =
                            voice->decay_time /
                            (1.0f + decay_control * 3.0f);

                        if (decay_seconds < 0.03f)
                            decay_seconds = 0.03f;

                        voice->env -=
                            (1.0f - voice->sustain_level) /
                            (SR * decay_seconds);

                        if (voice->env < voice->sustain_level)
                            voice->env = voice->sustain_level;
                    }

                    voice->lpg += 0.001f * v_lpg_control;

                    if (voice->lpg > 1.0f)
                        voice->lpg = 1.0f;
                } else {
                    float release_seconds =
                        voice->release_time *
                        (1.0f + decay_control * 3.0f);

                    if (drone_on)
                        release_seconds *= 3.0f;

                    if (release_seconds < 0.06f)
                        release_seconds = 0.06f;

                    float coefficient = expf(
                        -1.0f / (SR * release_seconds)
                    );

                    voice->env *= coefficient;
                    voice->lpg *= coefficient;
                }
            }

            /* Ball-controlled filter */

            float cutoff = voice->noise_voice ? 0.12f :
                (0.008f + v_filter_control * (0.20f + lpg_response * 0.16f));

            if (preset == 8)
                cutoff += v_tilt * 0.12f +
                          v_twist * 0.045f;

            cutoff = clampf(cutoff, 0.004f, 0.45f);

            voice->filter_state +=
                (signal - voice->filter_state) * cutoff;

            float filtered = voice->filter_state;

            /* Gentle resonance emphasis */
            float resonance =
                (filtered - signal) *
                (v_roll * 0.12f);

            filtered += resonance;

            /* Twist noise bypasses the tonal filter/resonance and all
               modulation-dependent processing. Keep it at a clear but
               restrained level, shaped only by its own gesture envelope. */
            if (voice->noise_voice)
                filtered = noise() * 0.34f;

            float envelope = voice->env;

            if (!adsr_mode && !voice->noise_voice)
                envelope *= voice->lpg;

            filtered *= envelope * voice->velocity;

            /* Sequencer has a healthy level so its notes remain
               audible alongside keyboard voices. */
            float voice_level = voice->noise_voice ? 0.48f :
                (voice->sequence_voice ? 0.22f : 0.19f);

            if (preset >= 5)
                voice_level *= 0.85f;

            filtered *= voice_level;

            left += filtered;
            right += filtered;
            if (voice->ball_voice)
                ball_send += filtered;

            if (voice->env < 0.0004f)
                voice->active = 0;
        }

        /* Percussion remains independent of synth envelope mode. */

        for (int d = 0; d < DRUMS; d++) {
            if (!drums[d].active) continue;

            float drum_mod = (ball_mode == 0 || ball_mode == 1)
                ? smooth_twist : 0.0f;
            float sample = drum_sample(
                &drums[d],
                drum_mod,
                decay_control
            );

            left += sample;
            right += sample;
            ball_send += sample;
        }

        /* Echo */

        if (fx_on) {
            uint32_t read_pos =
                (delay_pos + DELAY_SIZE - 1800) %
                DELAY_SIZE;

            float echo_l = delay_l[read_pos];
            float echo_r = delay_r[read_pos];

            delay_l[delay_pos] =
                left + echo_l * 0.48f;

            delay_r[delay_pos] =
                right + echo_r * 0.48f;

            left += echo_r * 0.3f;
            right += echo_l * 0.3f;
        } else {
            delay_l[delay_pos] = 0.0f;
            delay_r[delay_pos] = 0.0f;
        }

        delay_pos++;

        if (delay_pos >= DELAY_SIZE)
            delay_pos = 0;

        /* Airborne reverb fades in almost immediately and fades out
           after the ball is caught. Four modulated feedback delays
           create a diffuse, shimmering tail without changing pitch. */
        if (throw_active) {
            throw_mix += 0.0060f;
            if (throw_mix > 1.0f) throw_mix = 1.0f;
        } else {
            throw_mix -= 0.00025f;
            if (throw_mix < 0.0f) throw_mix = 0.0f;
        }

        reverb_phase += TAU * 0.17f / SR;
        if (reverb_phase >= TAU) reverb_phase -= TAU;

        int mod1 = (int)(sinf(reverb_phase) * 7.0f);
        int mod2 = (int)(sinf(reverb_phase * 0.73f + 1.2f) * 11.0f);
        int ra = (int)((reverb_pos + REVERB_SIZE - 1493 + mod1)
                       % REVERB_SIZE);
        int rb = (int)((reverb_pos + REVERB_SIZE - 1877 + mod2)
                       % REVERB_SIZE);
        int rc = (int)((reverb_pos + REVERB_SIZE - 2137 - mod1)
                       % REVERB_SIZE);
        int rd = (int)((reverb_pos + REVERB_SIZE - 2593 - mod2)
                       % REVERB_SIZE);

        float da = reverb_a[ra];
        float db = reverb_b[rb];
        float dc = reverb_c[rc];
        float dd = reverb_d[rd];

        float input_l = left;
        float input_r = right;
        /* Dedicated ball-layer send in BOTH modes. Sequence and keyboard
           remain dry; gesture notes and the shake knock get their own tail. */
        float reverb_source = ball_send;
        float mono_in = reverb_source * 0.58f;

        reverb_a[reverb_pos] =
            mono_in + (db * 0.31f + dc * 0.27f - dd * 0.19f) * 0.93f;
        reverb_b[reverb_pos] =
            mono_in + (dc * 0.29f + dd * 0.25f - da * 0.17f) * 0.93f;
        reverb_c[reverb_pos] =
            mono_in + (dd * 0.30f + da * 0.24f - db * 0.16f) * 0.93f;
        reverb_d[reverb_pos] =
            mono_in + (da * 0.28f + db * 0.26f - dc * 0.18f) * 0.93f;

        float wet_l = (da + dc) * 0.42f;
        float wet_r = (db + dd) * 0.42f;

        float ambient_wet = (ball_mode == 1) ? 0.48f : 0.36f;
        float shimmer_wet = throw_mix * 0.90f;
        float wet_amount = ambient_wet + shimmer_wet;

        if (ball_mode == 1) {
            /* Independent: additive ball-only ambience; dry sequence and
               keyboard signals pass through untouched. */
            left += wet_l * wet_amount;
            right += wet_r * wet_amount;
        } else {
            /* Add the ball ambience without ducking or pumping the sequence. */
            left += wet_l * wet_amount;
            right += wet_r * wet_amount;
        }

        reverb_pos++;
        if (reverb_pos >= REVERB_SIZE)
            reverb_pos = 0;

        left = clampf(left, -0.85f, 0.85f);
        right = clampf(right, -0.85f, 0.85f);

        out[i * 2] =
            (int32_t)(left * (float)FM1_AUDIO_MAX);

        out[i * 2 + 1] =
            (int32_t)(right * (float)FM1_AUDIO_MAX);
    }
}

/* =========================================================
   MAIN LOOP
   ========================================================= */

void loop(void)
{
    process_midi();
    process_buttons();
    process_keys();
    process_encoders();

    for (int i = 0; i < 6; i++)
        draw_panel_bar(i, (int)cc[i]);

    /* Internal drum type 1 = TOM, 0 = WOOD, 2 = SHAKE.
       Screen indicator order is TOM, WOOD, SHAKE. */

    if (hit_pending[1]) {
        fm1_lcd_fill_rect(12, 164, 49, 8, RED);
        hit_pending[1] = 0;
    }

    if (hit_pending[0]) {
        fm1_lcd_fill_rect(86, 164, 49, 8, BLUE);
        hit_pending[0] = 0;
    }

    if (hit_pending[2]) {
        fm1_lcd_fill_rect(160, 164, 49, 8, RED);
        hit_pending[2] = 0;
    }

    draw_panel_step(seq_step);
    draw_preset_label();
    draw_status();
}
