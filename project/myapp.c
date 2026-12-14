#include "exception.h"

#define REC_PREFIX "rec:"
#define REC_PREFIX_LEN (sizeof(REC_PREFIX) - 1U)

static const char *const cmdlist[] = {
    "play music",
    "play buzz",
    "play game",
    "Play Record",
    "Exit",
};
#define CMDLIST_LEN (sizeof(cmdlist) / sizeof(cmdlist[0]))

static void trim_newline(char *s)
{
    if (!s)
    {
        return;
    }
    s[strcspn(s, "\r\n")] = '\0';
}

static void *get_cmd_from_user(void *arg)
{
    char *result = malloc(MAX_CMD_BUF);
    char cmd[MAX_CMD_BUF];
    char sub_cmd[MAX_CMD_BUF];

    (void)arg;
    if (!result)
    {
        pthread_exit(NULL);
    }

    printf("Input Command:\n");
    for (size_t i = 0; i < CMDLIST_LEN; i++)
    {
        printf("[%zu] : %s\n", i, cmdlist[i]);
    }

    if (fgets(cmd, sizeof(cmd), stdin) == NULL)
    {
        snprintf(result, MAX_CMD_BUF, "quit");
        pthread_exit(result);
    }
    trim_newline(cmd);

    if (strcasecmp(cmd, "play music") == 0)
    {
        print_playlist();
        printf("Select song title: ");
        fflush(stdout);
        if (fgets(sub_cmd, sizeof(sub_cmd), stdin) == NULL)
        {
            snprintf(result, MAX_CMD_BUF, "error");
            pthread_exit(result);
        }
        trim_newline(sub_cmd);
        snprintf(result, MAX_CMD_BUF, "%s", sub_cmd);
        pthread_exit(result);
    }

    if (strcasecmp(cmd, "Play Record") == 0)
    {
        printrecordlist();
        printf("Select recorded song title: ");
        fflush(stdout);
        if (fgets(sub_cmd, sizeof(sub_cmd), stdin) == NULL)
        {
            snprintf(result, MAX_CMD_BUF, "error");
            pthread_exit(result);
        }
        trim_newline(sub_cmd);
        if (sub_cmd[0] == '\0')
        {
            snprintf(result, MAX_CMD_BUF, "error");
            pthread_exit(result);
        }
        snprintf(result, MAX_CMD_BUF, "%s%.*s",
            REC_PREFIX,
            (int)(MAX_CMD_BUF - REC_PREFIX_LEN - 1U),
            sub_cmd);
            pthread_exit(result);
    }

    if (strcasecmp(cmd, "play buzz") == 0 ||
        strcasecmp(cmd, "play game") == 0 ||
        strcasecmp(cmd, "Exit") == 0)
    {
        snprintf(result, MAX_CMD_BUF, "%s", cmd);
        pthread_exit(result);
    }

    snprintf(result, MAX_CMD_BUF, "error");
    pthread_exit(result);
}

int main(int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    read_songs_list_from_file();
    for (;;)
    {
        pthread_t tid;
        void *thread_ret = NULL;

        if (pthread_create(&tid, NULL, get_cmd_from_user, NULL) != 0)
        {
            perror("pthread_create");
            break;
        }
        if (pthread_join(tid, &thread_ret) != 0)
        {
            perror("pthread_join");
            break;
        }

        char *cmd_str = (char *)thread_ret;
        if (!cmd_str || strcmp(cmd_str, "quit") == 0)
        {
            free(cmd_str);
            break;
        }

        if (strcmp(cmd_str, "error") == 0)
        {
            fprintf(stderr, "myapp: invalid command\n");
            free(cmd_str);
            continue;
        }

        if (strcasecmp(cmd_str, "Exit") == 0)
        {
            free(cmd_str);
            write_songs_list_to_file(seq_cnt, seq_cnt);
            return EXIT_SUCCESS;
        }

        pid_t pid = fork();
        if (pid < 0)
        {
            perror("fork");
            free(cmd_str);
            continue;
        }

        if (pid == 0)
        {
            int rc = EXIT_SUCCESS;
            if (strcasecmp(cmd_str, "play buzz") == 0)
            {
                pthread_t buzz_mode_tid;
                if (pthread_create(&buzz_mode_tid, NULL, control_play_buzz_mode, NULL) == 0)
                {
                    pthread_join(buzz_mode_tid, NULL);
                }
                else
                {
                    perror("main: pthread_create(control_play_buzz_mode)");
                    rc = EXIT_FAILURE;
                }
            }
            else if (strncmp(cmd_str, REC_PREFIX, REC_PREFIX_LEN) == 0)
            {
                const char *rec_title = cmd_str + REC_PREFIX_LEN;
                if (playrecord_by_title(rec_title) != 0)
                {
                    fprintf(stderr, "main: failed to play recorded song '%s'\n", rec_title);
                    rc = EXIT_FAILURE;
                }
            }
            else
            {
                if (play_song_by_title(cmd_str) != 0)
                {
                    fprintf(stderr, "main: failed to play song '%s'\n", cmd_str);
                    rc = EXIT_FAILURE;
                }
            }
            free(cmd_str);
            _exit(rc);
        }

        free(cmd_str);
        int status = 0;
        if (waitpid(pid, &status, 0) < 0)
        {
            perror("waitpid");
        }
    }

    return EXIT_SUCCESS;
}