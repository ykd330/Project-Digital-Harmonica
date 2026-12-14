#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <pthread.h>
#include <semaphore.h>
#include "my_ioctl.h"
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/wait.h>


#define DEV_NAME_SENS   "/dev/myhcsr04"
#define DEV_NAME_BUZZ   "/dev/mybuzzer"
#define DEV_NAME_LED    "/dev/devtest"
#define DEV_NAME_KEY    "/dev/mykey"
#define FILENAME "SongList.txt"

#define RBUF_MAX        100
#define DEBOUNCING      50
#define MAX_CMD_BUF     4096
#define MAX_NOTE_BUF    4096

#define MAX_SLOTS           8U
#define MAX_EVENTS          128U
#define EVENT_BYTES         8U
#define RECORD_BUF_SIZE     (1U + (MAX_EVENTS * EVENT_BYTES) + 1U)

#define MAX_RECORD_SONGS 100
#define MAX_RECODE_NOTES 1024

#define MAIN_KEY_DEBOUNCE_SAMPLES   3U
#define MAIN_KEY_RELEASE_GRACE_MS   60ULL
#define MAIN_KEY_LONG_HOLD_MS       2000ULL
#define COMBO_EXIT_HOLD_MS          80ULL

typedef struct {
    uint32_t freq_hz;
    uint16_t duration_ms;
    uint16_t gap_ms;
} buzzer_note_t;

typedef struct {
    const char *title;
    const buzzer_note_t *notes;
    size_t len;
} buzzer_song_t;

typedef struct {
    uint16_t dist;
    uint32_t hz;
    uint8_t gpio;
} mapping_t;

typedef struct {
    uint8_t seq_num;
    uint16_t name_len;
    char songs_name[128];
    uint32_t notes_len;
    buzzer_note_t notes[MAX_RECODE_NOTES];
} songs_recode_t;


extern bool seq_num_in_device[MAX_RECORD_SONGS];
extern uint16_t seq_cnt;

extern songs_recode_t songs_recode_list[MAX_RECORD_SONGS];
extern const mapping_t mapping_dist_note_led[];

#define MAP_LEN (sizeof(mapping_dist_note_led) / sizeof(mapping_dist_note_led[0]))

/* Songs len */
#define SONG_TURKISH_MARCH_LEN \
    (sizeof(song_turkish_march) / sizeof(song_turkish_march[0]))
#define SONG_CAN_CAN_LEN \
    (sizeof(song_can_can) / sizeof(song_can_can[0]))
#define SONG_RADETZKY_MARCH_LEN \
    (sizeof(song_radetzky_march) / sizeof(song_radetzky_march[0]))
#define SONG_TWINKLE_VAR_LEN \
    (sizeof(song_twinkle_var) / sizeof(song_twinkle_var[0]))
#define SONG_MEDLEY_CLASSIC_KIDS_LEN \
    (sizeof(song_medley_classic_kids) / sizeof(song_medley_classic_kids[0]))
#define SONG_MEDLEY_KIDS_LEN \
    (sizeof(song_medley_korean_kids) / sizeof(song_medley_korean_kids[0]))
#define SONG_ODE_TO_JOY_LEN \
    (sizeof(song_ode_to_joy) / sizeof(song_ode_to_joy[0]))
#define SONG_JINGLE_BELLS_LEN \
    (sizeof(song_jingle_bells) / sizeof(song_jingle_bells[0]))
#define SONG_JOY_TO_THE_WORLD_LEN \
    (sizeof(song_joy_to_the_world) / sizeof(song_joy_to_the_world[0]))
#define SONG_CANON_IN_D_LEN \
    (sizeof(song_canon_in_d) / sizeof(song_canon_in_d[0]))
#define SONG_SILENT_NIGHT_LEN \
    (sizeof(song_silent_night) / sizeof(song_silent_night[0]))
    
#define PLAYLIST_LEN (sizeof(basic_playlist) / sizeof(basic_playlist[0]))

#define MAP_LEN (sizeof(mapping_dist_note_led) / sizeof(mapping_dist_note_led[0]))

/* play songs */
extern void print_playlist(void);
extern int play_song_by_title(const char *title);

/* play buzz */
extern void *control_play_buzz_mode(void *arg);
extern uint64_t timespec_diff_ms(const struct timespec *start,
                                 const struct timespec *end);

extern void match_dist_index(void);
extern void map_sig_usr(int sig);
extern void *get_key(void *arg);
extern void *cont_buzz(void *arg);
extern void *cont_led(void *arg);
extern void *get_dist(void *arg);

/* record */
extern songs_recode_t playlist[MAX_RECORD_SONGS];
extern void printrecordlist(void);
extern int playrecord_by_title(const char *title);


/* file */
extern void read_songs_list_from_file(void);
extern void write_songs_list_to_file(uint8_t seq_cnt, int song_count);