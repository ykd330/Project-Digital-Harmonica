#include "exception.h"

songs_recode_t playlist[MAX_RECORD_SONGS];
uint16_t seq_cnt = 0;

enum read_state {
    STATE_IDLE = 0,
    STATE_SEQ,
    STATE_NAMELEN,
    STATE_NAME,
    STATE_NOTELEN,
    STATE_NOTES
};

void read_songs_list_from_file(void)
{
    const char header[] = "records:";
    const size_t header_len = sizeof(header) - 1;
    char buf[sizeof(header)];
    char c = 0;
    uint8_t seq_cnt = 0;
    uint32_t f = 0;
    uint16_t in = 0;
    int song_idx = 0;
    int name_pos = 0;
    enum read_state state = STATE_IDLE;
    ssize_t ret;
    int songs_fd;

    songs_fd = open(FILENAME, O_RDONLY);
    if (songs_fd < 0) {
        printf("error: open %s (%d)\n", strerror(errno), __LINE__);
        return;
    }

    ret = read(songs_fd, buf, header_len);
    if (ret != (ssize_t)header_len) {
        printf("error: header read %s (%d)\n", strerror(errno), __LINE__);
        close(songs_fd);
        return;
    }
    buf[header_len] = '\0';

    if (strcmp(buf, header) != 0) {
        printf("error: invalid header '%s' (%d)\n", buf, __LINE__);
        close(songs_fd);
        return;
    }

    ret = read(songs_fd, &seq_cnt, sizeof(seq_cnt));
    if (ret != (ssize_t)sizeof(seq_cnt)) {
        printf("error: seq_cnt read %s (%d)\n", strerror(errno), __LINE__);
        close(songs_fd);
        return;
    }

    while ((ret = read(songs_fd, &c, 1)) == 1) {
        if (state == STATE_IDLE) {
            if (c == ',') {
                state = STATE_SEQ;
            }
            continue;
        }

        if (state == STATE_NAME) {
    if (c == ',') {
        playlist[song_idx].songs_name[name_pos] = '\0';
        name_pos = 0;
        state = STATE_NOTELEN;
    } else if (name_pos < (int)sizeof(playlist[song_idx].songs_name) - 1) {
        playlist[song_idx].songs_name[name_pos++] = c;
    }
    continue;
}

        if (c == ',') {
            if (state < STATE_NOTES) {
                state++;
            }
            continue;
        }

        switch (state) {
        case STATE_SEQ:
            if (c >= '0' && c <= '9') {
                playlist[song_idx].seq_num = (uint8_t)(c - '0');
            }
            break;

        case STATE_NAMELEN:
            if (c >= '0' && c <= '9') {
                playlist[song_idx].name_len = (uint8_t)(c - '0');
            }
            break;

        case STATE_NOTELEN:
            if (c >= '0' && c <= '9') {
                playlist[song_idx].notes_len = (uint16_t)(c - '0');
            }
            break;

        case STATE_NOTES: {
            uint16_t note_len_save = playlist[song_idx].notes_len;
            buzzer_note_t read_notes;

            (void)c;

            for (uint16_t j = 0; j < note_len_save; j++) {
                if (read(songs_fd, &f, sizeof(f)) != (ssize_t)sizeof(f)) {
                    goto out_close;
                }
                if (read(songs_fd, &in, sizeof(in)) != (ssize_t)sizeof(in)) {
                    goto out_close;
                }
                read_notes.freq_hz = f;
                read_notes.duration_ms = in;

                if (read(songs_fd, &in, sizeof(in)) != (ssize_t)sizeof(in)) {
                    goto out_close;
                }
                read_notes.gap_ms = in;

                playlist[song_idx].notes[j] = read_notes;
            }

            song_idx++;
            state = STATE_IDLE;
            break;
        }

        default:
            break;
        }
    }

    if (ret < 0) {
        printf("error: %s (%d)\n", strerror(errno), __LINE__);
    }
    seq_cnt = song_idx + 1;
out_close:
    close(songs_fd);
}

static ssize_t write_all(int fd, const void *buf, size_t count)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t total = 0;

    while (total < count) {
        ssize_t n = write(fd, p + total, count - total);
        if (n < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        if (n == 0) {
            break;
        }
        total += (size_t)n;
    }

    return (ssize_t)total;
}

void write_songs_list_to_file(uint8_t seq_cnt, int song_count)
{
    const char header[] = "records:";
    const size_t header_len = sizeof(header) - 1;
    const char comma = ',';
    int songs_fd;

    if (song_count < 0) {
        printf("error: invalid song_count (%d)\n", __LINE__);
        return;
    }

    songs_fd = open(FILENAME, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (songs_fd < 0) {
        printf("error: open %s (%d)\n", strerror(errno), __LINE__);
        return;
    }

    if (write_all(songs_fd, header, header_len) != (ssize_t)header_len) {
        printf("error: header write %s (%d)\n", strerror(errno), __LINE__);
        goto out_close;
    }

    if (write_all(songs_fd, &seq_cnt, sizeof(seq_cnt)) != (ssize_t)sizeof(seq_cnt)) {
        printf("error: seq_cnt write %s (%d)\n", strerror(errno), __LINE__);
        goto out_close;
    }

    for (int i = 0; i < song_count; i++) {
        char seq_ch = (char)('0' + (playlist[i].seq_num % 10));
        char notelen_ch = (char)('0' + (playlist[i].notes_len % 10));
        size_t name_write_len = strnlen(playlist[i].songs_name, sizeof(playlist[i].songs_name) - 1);

        /* STATE_IDLE -> STATE_SEQ */
        if (write_all(songs_fd, &comma, 1) != 1 ||
            write_all(songs_fd, &seq_ch, 1) != 1) {
            printf("error: seq write %s (%d)\n", strerror(errno), __LINE__);
            goto out_close;
        }

        /* STATE_SEQ -> STATE_NAMELEN */
        if (write_all(songs_fd, &comma, 1) != 1 ||
            write_all(songs_fd, playlist[i].songs_name, name_write_len) != (ssize_t)name_write_len) {
            printf("error: name write %s (%d)\n", strerror(errno), __LINE__);
            goto out_close;
        }   

        /* STATE_NAMELEN -> STATE_NAME */
        if (write_all(songs_fd, &comma, 1) != 1 ||
            write_all(songs_fd, playlist[i].songs_name, name_write_len) != (ssize_t)name_write_len) {
            printf("error: name write %s (%d)\n", strerror(errno), __LINE__);
            goto out_close;
        }
        /* STATE_NAME -> STATE_NOTELEN */
        if (write_all(songs_fd, &comma, 1) != 1 ||
            write_all(songs_fd, &notelen_ch, 1) != 1) {
            printf("error: notelen write %s (%d)\n", strerror(errno), __LINE__);
            goto out_close;
        }

        /* STATE_NOTELEN -> STATE_NOTES (바이너리 노트 레코드) */
        if (write_all(songs_fd, &comma, 1) != 1) {
            printf("error: notes delimiter write %s (%d)\n", strerror(errno), __LINE__);
            goto out_close;
        }

        for (uint16_t j = 0; j < playlist[i].notes_len; j++) {
            uint32_t f = playlist[i].notes[j].freq_hz;
            uint16_t dur = playlist[i].notes[j].duration_ms;
            uint16_t gap = playlist[i].notes[j].gap_ms;

            if (write_all(songs_fd, &f, sizeof(f)) != (ssize_t)sizeof(f) ||
                write_all(songs_fd, &dur, sizeof(dur)) != (ssize_t)sizeof(dur) ||
                write_all(songs_fd, &gap, sizeof(gap)) != (ssize_t)sizeof(gap)) {
                printf("error: note[%u] write %s (%d)\n", j, strerror(errno), __LINE__);
                goto out_close;
            }
        }
    }

out_close:
    close(songs_fd);
}