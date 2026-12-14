#include "exception.h"

static int g_dist_avg;
static uint8_t mapped_index;
static volatile sig_atomic_t get_index_flags;
static uint8_t mapped_gpio;
static uint16_t mapped_hz;
static uint8_t trigger_state;
static uint8_t main_key_state;
static volatile sig_atomic_t g_buzz_stop;
static volatile sig_atomic_t g_dist_ready;

static pthread_mutex_t mtx_dist = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mtx_idx = PTHREAD_MUTEX_INITIALIZER;
static pthread_mutex_t mtx_key = PTHREAD_MUTEX_INITIALIZER;

const mapping_t mapping_dist_note_led[] = {
    {7, 262, 3},
    {11, 294, 4},
    {15, 330, 5},
    {19, 349, 6},
    {23, 392, 7},
    {27, 440, 8},
    {31, 494, 9},
    {35, 523, 10},
    {39, 587, 11},
    {43, 659, 12},
    {47, 698, 13},
    {51, 784, 14},
    {55, 880, 15},
    {59, 988, 16},
    {0, 0, 0},
};

void *get_dist(void *arg)
{
    pthread_t owner_tid = (pthread_t)(uintptr_t)arg;
    int dist_sum = 0;
    int incount = 0;
    int save_dist = 0;
    bool has_prev_dist = false;

    while (!g_buzz_stop)
    {
        int fd = open(DEV_NAME_SENS, O_RDWR);
        int dist = 0;

        if (fd < 0)
        {
            perror("get_dist: open(DEV_NAME_SENS)");
            usleep(50 * 1000U);
            continue;
        }
        if (ioctl(fd, MY_IOCTL_CMD_GET_DIST, &dist) < 0)
        {
            perror("get_dist: ioctl(MY_IOCTL_CMD_GET_DIST)");
        }
        else if (dist > 0)
        {
            if (!has_prev_dist)
            {
                save_dist = dist;
                has_prev_dist = true;
            }

            if ((save_dist + (30 * (58 * 3)) <= dist) ||
                (save_dist - (40 * (58 * 3)) >= dist))
            {
                dist_sum += save_dist;
            }
            else
            {
                dist_sum += dist;
                save_dist = dist;
            }
            incount++;
        }
        close(fd);

        if (incount >= 4)
        {
            int avg = (((dist_sum + 2) / 4) / 58);
            dist_sum = 0;
            incount = 0;

            pthread_mutex_lock(&mtx_dist);
            g_dist_avg = avg;
            pthread_mutex_unlock(&mtx_dist);
            printf("dist_avg=%d\n", avg);
            fflush(stdout);

            g_dist_ready = 1;
            if (pthread_kill(owner_tid, SIGUSR1) != 0)
            {
                perror("get_dist: pthread_kill(SIGUSR1)");
            }
        }
        usleep(40 * 1000U);
    }
    return NULL;
}

void *cont_led(void *arg)
{
    uint8_t gpio = (uint8_t)(uintptr_t)arg;
    int fd = open(DEV_NAME_LED, O_RDWR);

    if (fd < 0)
    {
        perror("cont_led: open(DEV_NAME_LED)");
        return NULL;
    }
    if (ioctl(fd, MY_IOCTL_CMD_LED_CLEAR, NULL) < 0)
    {
        perror("cont_led: ioctl(MY_IOCTL_CMD_LED_CLEAR)");
    }
    if (gpio != 0U)
    {
        int gpio_val = (int)gpio;
        if (gpio_val != 0)
        {
            if (ioctl(fd, MY_IOCTL_CMD_LED_ON_GPIO, &gpio_val) < 0)
            {
                perror("cont_led: ioctl(MY_IOCTL_CMD_LED_ON_GPIO)");
            }
        }
    }
    else if(gpio == 0U)
    {
        if (ioctl(fd, MY_IOCTL_CMD_LED_CLEAR, NULL) < 0)
        {
            perror("cont_led: ioctl(MY_IOCTL_CMD_LED_CLEAR)");
        }
    }
    close(fd);
    return NULL;
}

void *cont_buzz(void *arg)
{
    int buzz_fd = open(DEV_NAME_BUZZ, O_RDWR);
    uint16_t prev_hz = 0U;
    uint8_t prev_trig = 0U;

    (void)arg;
    if (buzz_fd < 0)
    {
        perror("cont_buzz: open(DEV_NAME_BUZZ)");
        return NULL;
    }

    while (!g_buzz_stop)
    {
        uint8_t trig = 0U;
        uint16_t hz = 0U;

        pthread_mutex_lock(&mtx_key);
        trig = trigger_state;
        pthread_mutex_unlock(&mtx_key);

        pthread_mutex_lock(&mtx_idx);
        hz = mapped_hz;
        pthread_mutex_unlock(&mtx_idx);

        if (trig && hz > 0U)
        {
            if (!prev_trig || prev_hz != hz)
            {
                uint32_t freq_to_send = (uint32_t)hz;
                if (ioctl(buzz_fd, MY_IOCTL_CMD_BUZZER_ON, &freq_to_send) < 0)
                {
                    perror("cont_buzz: ioctl(MY_IOCTL_CMD_BUZZER_ON)");
                }
            }
        }
        else
        {
            if (prev_trig || prev_hz != 0U)
            {
                if (ioctl(buzz_fd, MY_IOCTL_CMD_BUZZER_OFF) < 0)
                {
                    perror("cont_buzz: ioctl(MY_IOCTL_CMD_BUZZER_OFF)");
                }
            }
        }

        prev_trig = trig;
        prev_hz = hz;
        usleep(20 * 1000U);
    }

    if (ioctl(buzz_fd, MY_IOCTL_CMD_BUZZER_OFF) < 0)
    {
        perror("cont_buzz: ioctl(MY_IOCTL_CMD_BUZZER_OFF) on exit");
    }
    close(buzz_fd);
    return NULL;
}

void *get_key(void *arg)
{
    int key_fd = open(DEV_NAME_KEY, O_RDWR);
    (void)arg;

    if (key_fd < 0)
    {
        perror("get_key: open(DEV_NAME_KEY)");
        return NULL;
    }

    while (!g_buzz_stop)
    {
        uint8_t t_val = 0U;
        uint8_t m_val = 0U;

        if (ioctl(key_fd, MY_IOCTL_CMD_RETURN_TIRGGER_KEY_VALUE, &t_val) < 0)
        {
            perror("get_key: ioctl(RETURN_TIRGGER_KEY_VALUE)");
        }
        if (ioctl(key_fd, MY_IOCTL_CMD_RETURN_MAIN_KEY_VALUE, &m_val) < 0)
        {
            perror("get_key: ioctl(RETURN_MAIN_KEY_VALUE)");
        }

        pthread_mutex_lock(&mtx_key);
        trigger_state = t_val;
        main_key_state = m_val;
        pthread_mutex_unlock(&mtx_key);

        usleep(20 * 1000U);
    }

    close(key_fd);
    return NULL;
}


void map_sig_usr(int sig)
{
    (void)sig;
    if (g_dist_ready)
    {
        g_dist_ready = 0;
        get_index_flags = 1;
    }
}

void match_dist_index(void)
{
    int raw_dist = 0;
    uint16_t cur_dist = 0;

    pthread_mutex_lock(&mtx_dist);
    raw_dist = g_dist_avg;
    pthread_mutex_unlock(&mtx_dist);

    get_index_flags = 0;
    if (raw_dist <= 0)
    {
        pthread_mutex_lock(&mtx_idx);
        mapped_hz = 0U;
        mapped_gpio = 0U;
        pthread_mutex_unlock(&mtx_idx);
        return;
    }
    cur_dist = (uint16_t)raw_dist;
    for (size_t i = 0; i < MAP_LEN; i++)
    {
        uint16_t base = mapping_dist_note_led[i].dist;
        if (base > 0U && cur_dist >= base && cur_dist < (base + 4U))
        {
            pthread_mutex_lock(&mtx_idx);
            mapped_index = (uint8_t)i;
            mapped_gpio = mapping_dist_note_led[i].gpio;
            mapped_hz = (uint16_t)mapping_dist_note_led[i].hz;
            pthread_mutex_unlock(&mtx_idx);
            
            printf("match: dist=%u idx=%zu gpio=%u hz=%u\n", cur_dist, i, mapping_dist_note_led[i].gpio, mapping_dist_note_led[i].hz);
            return;
        }
    }
    pthread_mutex_lock(&mtx_idx);
    mapped_index = 0;
    mapped_gpio = 0;
    mapped_hz = 0;
    pthread_mutex_unlock(&mtx_idx);
    printf("match: dist=%u idx=%u gpio=%u hz=%u\n", cur_dist, 0, 0, 0);
    return;
}

uint64_t timespec_diff_ms(const struct timespec *start,
                                 const struct timespec *end)
{
    time_t sec = end->tv_sec - start->tv_sec;
    long nsec = end->tv_nsec - start->tv_nsec;

    if (nsec < 0)
    {
        sec -= 1;
        nsec += 1000000000L;
    }
    if (sec < 0)
    {
        return 0ULL;
    }
    return ((uint64_t)sec * 1000ULL) + ((uint64_t)nsec / 1000000ULL);
}

void record_play_note(buzzer_note_t *record_note)
{
    uint8_t trig = 0;
    uint16_t hz = 0;
    struct timespec hold_start = {0};
    struct timespec hold_end = {0};

    if (!record_note) {
        return;
    }

    pthread_mutex_lock(&mtx_key);
    trig = trigger_state;
    pthread_mutex_unlock(&mtx_key);

    pthread_mutex_lock(&mtx_idx);
    hz = mapped_hz;
    pthread_mutex_unlock(&mtx_idx);

    if (trig > 0) {
        clock_gettime(CLOCK_MONOTONIC, &hold_start);
        record_note->freq_hz = hz;

        for (;;) {
            pthread_mutex_lock(&mtx_key);
            trig = trigger_state;
            pthread_mutex_unlock(&mtx_key);

            if (trig == 0) {
                break;
            }
            usleep(200);
        }

        clock_gettime(CLOCK_MONOTONIC, &hold_end);
        record_note->duration_ms = (uint16_t)timespec_diff_ms(&hold_start, &hold_end);
        record_note->gap_ms = 0;
    }
}

void *save_record_in_buffer(void *arg)
{
    size_t song_idx = (size_t)(uintptr_t)arg;
    uint8_t trig = 0;
    uint8_t main_pressed = 0;
    uint16_t note_cnt = 0;
    struct timespec gap_start = {0};
    struct timespec gap_end = {0};
    uint16_t pending_gap_ms = 0;

    usleep(50 * 1000U);

    for (;;) {
        if (g_buzz_stop || note_cnt >= MAX_RECODE_NOTES) {
            break;
        }

        pthread_mutex_lock(&mtx_key);
        trig = trigger_state;
        main_pressed = main_key_state;
        pthread_mutex_unlock(&mtx_key);

        if (main_pressed) {
            break;
        }

        if (trig) {
            record_play_note(&playlist[song_idx].notes[note_cnt]);
            playlist[song_idx].notes[note_cnt].gap_ms = pending_gap_ms;
            pending_gap_ms = 0;
            note_cnt++;
        } else {
            clock_gettime(CLOCK_MONOTONIC, &gap_start);
            for (;;) {
                if (g_buzz_stop) {
                    break;
                }

                pthread_mutex_lock(&mtx_key);
                trig = trigger_state;
                main_pressed = main_key_state;
                pthread_mutex_unlock(&mtx_key);

                if (trig || main_pressed) {
                    clock_gettime(CLOCK_MONOTONIC, &gap_end);
                    pending_gap_ms = (uint16_t)timespec_diff_ms(&gap_start, &gap_end);
                    break;
                }
                usleep(20 * 1000U);
            }
        }
    }

    playlist[song_idx].notes_len = note_cnt;
    return NULL;
}

void *control_play_buzz_mode(void *arg)
{
    struct sigaction sa;
    pthread_t dist_tid, led_tid, buzz_tid, key_tid, record_tid;
    bool key_started = false;
    bool record_active = false;

    struct timespec hold_start = {0};
    struct timespec release_start = {0};
    bool hold_active = false;
    bool stable_pressed = false;
    bool releasing = false;
    uint8_t press_cnt = 0U;

    (void)arg;
    g_buzz_stop = 0;
    g_dist_ready = 0;
    get_index_flags = 0;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = map_sig_usr;
    sigemptyset(&sa.sa_mask);
    if (sigaction(SIGUSR1, &sa, NULL) != 0) {
        perror("control_play_buzz_mode: sigaction(SIGUSR1)");
    }

    if (pthread_create(&dist_tid, NULL, get_dist, (void *)(uintptr_t)pthread_self()) != 0) {
        perror("control_play_buzz_mode: pthread_create(get_dist)");
        g_buzz_stop = 1;
        return NULL;
    }
    if (pthread_create(&buzz_tid, NULL, cont_buzz, NULL) != 0) {
        perror("control_play_buzz_mode: pthread_create(cont_buzz)");
        g_buzz_stop = 1;
        pthread_join(dist_tid, NULL);
        return NULL;
    }
    if (pthread_create(&key_tid, NULL, get_key, NULL) != 0) {
        perror("control_play_buzz_mode: pthread_create(get_key)");
        g_buzz_stop = 1;
        pthread_join(buzz_tid, NULL);
        pthread_join(dist_tid, NULL);
        return NULL;
    }
    key_started = true;

    while (!g_buzz_stop) {
        uint8_t gpio_to_set = 0U;
        bool need_led = false;
        uint8_t raw_main = 0U;
        bool raw_pressed = false;
        struct timespec now;

        if (get_index_flags) {
            match_dist_index();
            pthread_mutex_lock(&mtx_idx);
            gpio_to_set = mapped_gpio;
            pthread_mutex_unlock(&mtx_idx);
            need_led = true;
        }

        if (need_led) {
            if (pthread_create(&led_tid, NULL, cont_led, (void *)(uintptr_t)gpio_to_set) != 0) {
                perror("control_play_buzz_mode: pthread_create(cont_led)");
            } else {
                pthread_join(led_tid, NULL);
            }
        }

        pthread_mutex_lock(&mtx_key);
        raw_main = main_key_state;
        pthread_mutex_unlock(&mtx_key);

        raw_pressed = (raw_main != 0U);

        clock_gettime(CLOCK_MONOTONIC, &now);

        if (raw_pressed) {
            releasing = false;
            if (!stable_pressed) {
                press_cnt++;
                if (press_cnt >= MAIN_KEY_DEBOUNCE_SAMPLES) {
                    stable_pressed = true;
                    hold_active = true;
                    hold_start = now;
                    press_cnt = 0U;
                }
            } else if (hold_active &&
                       timespec_diff_ms(&hold_start, &now) >= MAIN_KEY_LONG_HOLD_MS) {
                g_buzz_stop = 1;
                break;
            }
        } else {
            press_cnt = 0U;
            if (stable_pressed) {
                if (!releasing) {
                    releasing = true;
                    release_start = now;
                } else if (timespec_diff_ms(&release_start, &now) >= MAIN_KEY_RELEASE_GRACE_MS) {
                    stable_pressed = false;
                    releasing = false;

                    if (hold_active) {
                        hold_active = false;
                        if (seq_cnt < MAX_RECORD_SONGS) {
                            size_t song_idx = (size_t)seq_cnt;
                            if (pthread_create(&record_tid, NULL, save_record_in_buffer,
                                               (void *)(uintptr_t)song_idx) == 0) {
                                record_active = true;
                                pthread_join(record_tid, NULL);
                                record_active = false;

                                if (playlist[song_idx].notes_len > 0U) {
                                    char title_buf[sizeof(playlist[song_idx].songs_name)];
                                    size_t max_len = sizeof(playlist[song_idx].songs_name) - 1U;
                                    size_t title_len = 0U;
                                    uint8_t next_seq = (uint8_t)(seq_cnt + 1U);

                                    playlist[song_idx].seq_num = next_seq;

                                    printf("\nEnter song title: ");
                                    fflush(stdout);

                                    if (fgets(title_buf, sizeof(title_buf), stdin) != NULL) {
                                        title_buf[strcspn(title_buf, "\r\n")] = '\0';
                                        title_len = strnlen(title_buf, max_len);
                                    }

                                    if (title_len == 0U) {
                                        snprintf(playlist[song_idx].songs_name,
                                                 sizeof(playlist[song_idx].songs_name),
                                                 "record_%u",
                                                 (unsigned int)next_seq);
                                        title_len = strnlen(playlist[song_idx].songs_name, max_len);
                                    } else {
                                        memcpy(playlist[song_idx].songs_name, title_buf, title_len);
                                        playlist[song_idx].songs_name[title_len] = '\0';
                                    }

                                    playlist[song_idx].name_len = (uint16_t)title_len;
                                    seq_cnt++;
                                }
                                
                            } else {
                                perror("control_play_buzz_mode: pthread_create(save_record_in_buffer)");
                            }
                        }
                    }
                }
            }
        }

        usleep(20 * 1000U);
    }

    g_buzz_stop = 1;
    if (record_active) {
        pthread_join(record_tid, NULL);
    }
    if (key_started) {
        pthread_join(key_tid, NULL);
    }
    pthread_join(buzz_tid, NULL);
    pthread_join(dist_tid, NULL);
    return NULL;
}