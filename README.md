# Project-Digital-Harmonica

> RaspberryPi5의 EmbeddedLinux 환경을 이용하여 버저로 하모니카처럼 연주할 수 있는 장치를 구현

| 기간 | 인원 · 역할 |
|---|---|
| 2026.12.10 ~ 2026.12.15 (약 4.5일) | 개인 |

## 1. 프로젝트 개요

전용 Linux 기반 OS가 탑재된 RaspberryPi5와 그 주변 장치를 이용하여 버저 및 초음파 센서를 제어하고 초음파 센서를 통해 입력된 값에 맞게 음을 출력하는 기능을 구현하는 프로젝트 입니다.

## 2. 시스템 구성

### 시스템 흐름도
<details>
    <summary>시스템 흐름도</summary> 

```mermaid
flowchart TB
    subgraph HW["하드웨어 (Raspberry Pi / RP1)"]
        HCSR["HC-SR04 초음파 센서\n(TRIG GPIO 27 / ECHO GPIO 20)"]
        KEYHW["버튼 스위치\n(TRIGGER GPIO 21 / MAIN GPIO 19)"]
        LEDHW["LED \n(GPIO 3~16)"]
        BUZZHW["부저\n(PWM 디바이스)"]
        DISK["SongList.txt\n(비휘발성 저장소)"]
    end

    subgraph KERNEL["커널 공간 드라이버 (major 120)"]
        HCS_DRV["hcs.c (minor 4)\nMY_IOCTL_CMD_GET_DIST"]
        KEY_DRV["key_2.c (minor 12)\nMY_IOCTL_CMD_RETURN_*_KEY_VALUE"]
        LED_DRV["devtest_2.c (minor 0..3)\nMY_IOCTL_CMD_LED_*"]
        BUZZ_DRV["buzz_2.c (minor 8)\nMY_IOCTL_CMD_BUZZER_ON/OFF"]
    end

    subgraph USER["유저 공간 애플리케이션 (myapp)"]
        MAIN_T["메인 루프 / 명령 입력\n(SIGINT, SIGTERM 플래그 감시)"]
        FILE_IO["file_2.c\nread_songs_list_from_file\nwrite_songs_list_to_file"]
        BUZZ_MODE["harm_2.c: control_play_buzz_mode\n실시간 연주 + 녹음"]
        T_DIST["get_dist 스레드"]
        T_KEY["get_key 스레드"]
        T_BUZZ["cont_buzz 스레드"]
        T_REC["save_record_in_buffer\n& record_play_note"]
        PLAY_P["자식 프로세스 (fork)\n곡 / 녹음 재생"]
    end

    HCSR <-->|"TRIG / ECHO IRQ"| HCS_DRV
    KEYHW -->|"RIO_IN (0x08) 디바운스 타이머"| KEY_DRV
    LED_DRV -->|"RIO_SET_OUT / RIO_CLR_OUT"| LEDHW
    BUZZ_DRV -->|"pwm_apply_might_sleep"| BUZZHW

    MAIN_T -->|"시작/종료 시"| FILE_IO
    FILE_IO <--> DISK

    MAIN_T -->|"play buzz"| BUZZ_MODE
    BUZZ_MODE --> T_DIST
    BUZZ_MODE --> T_KEY
    BUZZ_MODE --> T_BUZZ
    BUZZ_MODE -->|"메인 키 롱홀드"| T_REC

    T_DIST -->|"ioctl(GET_DIST)"| HCS_DRV
    T_KEY -->|"ioctl(RETURN_*_KEY_VALUE)"| KEY_DRV
    T_BUZZ -->|"ioctl(BUZZER_ON/OFF)"| BUZZ_DRV
    BUZZ_MODE -->|"ioctl(LED_SET_GPIO)"| LED_DRV
    T_REC -->|"ioctl(LED_SET_GPIO)"| LED_DRV

    MAIN_T -->|"play music / Play Record"| PLAY_P
    PLAY_P --> BUZZ_DRV
    PLAY_P --> LED_DRV
```

---

## 2. 실시간 연주 및 녹음(`play buzz`) 시퀀스 흐름

```mermaid
sequenceDiagram
    autonumber
    participant Main as control_play_buzz_mode
    participant DistT as get_dist
    participant KeyT as get_key
    participant BuzzT as cont_buzz
    participant RecT as save_record_in_buffer
    participant K_HCS as hcs.c
    participant K_KEY as key_2.c
    participant K_LED as devtest_2.c
    participant K_BUZZ as buzz_2.c

    Main->>DistT: pthread_create
    Main->>BuzzT: pthread_create
    Main->>KeyT: pthread_create

    loop 거리 측정 및 발행
        DistT->>K_HCS: ioctl(MY_IOCTL_CMD_GET_DIST)
        K_HCS-->>DistT: 필터링된 평균 거리(cm)
        DistT->>DistT: publish_dist_avg(dist)\n(g_dist_seq++, cond_dist broadcast)
    end

    loop 키 상태 폴링
        KeyT->>K_KEY: ioctl(RETURN_TIRGGER_KEY_VALUE)
        KeyT->>K_KEY: ioctl(RETURN_MAIN_KEY_VALUE)
        K_KEY-->>KeyT: 디바운스 확정 상태(0/1)
        KeyT->>KeyT: trigger_state, main_key_state 갱신
    end

    loop 거리 매핑 / LED / 부저 제어
        Main->>Main: poll_new_dist_sample()
        Main->>Main: match_dist_index() -> mapped_hz, mapped_gpio
        Main->>K_LED: ioctl(MY_IOCTL_CMD_LED_SET_GPIO)
        BuzzT->>BuzzT: trigger_state & mapped_hz 확인
        alt trigger == 1 && hz > 0
            BuzzT->>K_BUZZ: ioctl(MY_IOCTL_CMD_BUZZER_ON, hz)
        else
            BuzzT->>K_BUZZ: ioctl(MY_IOCTL_CMD_BUZZER_OFF)
        end
    end

    alt 메인 키 길게 누름(MAIN_KEY_LONG_HOLD_MS)
        Main->>RecT: pthread_create(save_record_in_buffer)
        loop 녹음 중(메인 키 입력 전까지)
            RecT->>RecT: trigger_state 감지 시 record_play_note()
            RecT->>RecT: freq_hz, duration_ms, gap_ms 기록\n(MIN_NOTE_MS 미만 단음 병합)
        end
        RecT-->>Main: notes_len 및 [REC_DUMP] 출력 후 종료
        Main->>Main: 곡 제목 입력 후 playlist / seq_cnt 갱신
    end
```

---

## 3. 커널 드라이버 내부 동작 요약

* **`hcs.c` (`my_hcsr04`)**
  * `TRIG_GPIO(27)` 10us 펄스 출력 후 `GPIO_ECHO(20)` 인터럽트(`hcsr04_isr`)에서 상승·하강 간 `ktime_get()` 차분으로 펄스 폭(`us`)을 측정
  * 유효 범위(`3~75cm` 환산 `us`), 급격한 점프 이상치 필터링, `DIST_AVG_SAMPLES(3)` 누적 평균을 계산해 `cm` 단위로 반환
* **`key_2.c` (`my_device` minor 12)**
  * `10ms` 주기 커널 타이머(`key_debounce_timer`)가 `RIO_IN(0x08)`에서 `TRIGGER_KEY(21)`·`MAIN_KEY(19)` 핀을 읽어 액티브 로우 기준 `3틱(30ms)` 연속 일치 시 확정 상태 갱신
  * `spinlock_t`로 보호된 확정 상태를 `ioctl`로 유저 공간에 전달
* **`devtest_2.c` (`my_pdev` minor 0..3)**
  * `LED_GPIO_PINS(3~16)`을 출력으로 초기화하고 `led_lock` 스핀락 아래 `MY_IOCTL_CMD_LED_SET_GPIO` 등으로 LED 상태 제어
* **`buzz_2.c` (`my_buzzer` minor 8)**
  * 플랫폼 드라이버 `probe`에서 `pwm_get`으로 PWM 장치를 확보하고, 주파수(`Hz`)에 맞춰 `period`와 `duty_cycle`을 계산해 `pwm_apply_might_sleep`로 부저 온/오프 제어

---

## 4. 명령 루프 및 파일 저장 흐름 (`myapp` / `file_2.c`)

```mermaid
flowchart LR
    START["시작\nSIGINT/SIGTERM 핸들러 등록\nread_songs_list_from_file()"] --> LOOP{"!g_app_quit"}
    LOOP -->|"명령 입력"| CMD{"선택 명령"}
    CMD -->|"play buzz"| BUZZ["control_play_buzz_mode()"] --> LOOP
    CMD -->|"play music / Play Record"| FORK["fork() -> 자식 재생"] --> WAIT["waitpid()"] --> LOOP
    CMD -->|"Exit"| SAVE["write_songs_list_to_file()\n(SongList.txt)"] --> END["종료"]
    LOOP -->|"g_app_quit == 1\n(Ctrl+C / SIGTERM)"| SAVE
```

* **`file_2.c` 저장 형식:** `"records:"` 헤더 + 곡 수(`uint16_t`) 뒤 각 곡의 `seq_num`, `name_len`, `songs_name`, `notes_len`, 그리고 `[freq_hz, duration_ms, gap_ms]` 노트 배열을 `SongList.txt`에 직렬화해 저장하고 다시 읽어옵니다

---

</details>


### 부품 구성도
| 부품 | 역할 |
|:---:|---|
| RaspberryPi5 | 메인 장치 |
| HC-SR04 | 초음파 센서 |
| XY13 | 부저 |
| OS | Linux OS |
| LIGHT | LED |

## 3. 사용 기술

`C` · `Embedded Linux` · `Linux`

## 4. 동작 방식

- Play Music : 미리 저장된 음악 재생
  - Play Buzz : 전자 하모니카 연주 기능
    - 이 모드에서 GPIO19번 핀에 신호를 주면 녹음 모드 진입
    - GPIO21번 핀에 신호를 주면 신호를 주는 시점 부터 버저음을 기록, 신호를 주지 않으면 delay 취급하여 쉼표로 처리
    - 녹음 모드에서 GPIO19번 핀에 다시 신호를 주면 shell로 녹음본의 이름을 정할 수 있음
    - 녹음 모드에서 GPIO19번 핀을 길게 누르면 첫 메인 화면으로 돌아감
  - Play Record : 녹음 재생


## 5. 실행 방법

- myapp 실행
- 원하는 모드 지정
  - Play Music
  - Play Buzz
  - Play Record

## 6. 결과
* *성공* : 
  * 부저를 이용하여 원하는 음악을 연주할 수 있다.
  * 부저를 이용한 연주를 할 수 있다.
  * 파일 입출력 시스템을 이용하여 연주를 녹음하고 재생할 수 있다.

* *실패* :
  * 부저에서 출력되는 음 맞추기 게임 (DDR게임) 구현은 시간 부족으로 실패하였다.

## 7. 시행착오와 해결

| 문제 | 원인 | 해결 |
|---|---|---|
| 녹음본을 재생할 때 빠른 음 변화를 감지하지 못하고 첫 음으로 고정됨 | 녹음시 첫 음을 고정하고 시간만 측정하는 문제가 있었음 | 녹음 중에 부저의 음정 변화를 감지하고 이를 모두 note화 하도록 변경 |
| Play buzz 모드에서 부저음이 의도치 않게 자주 튀는 현상이 발생함 | 초음파 센서의 측정 한계로 인해 단일 측정 값이 변화가 심함 | 거리 측정 값을 1개만 사용하지 않고 3~5개 사용해 보고 측정 주기를 변경하며 적절한 측정 주기와 샘플 개수를 찾아 적용 |

## 8. 배운 점
Linux OS에서 제공하는 다양한 함수(fork, thread 등 프로세스 및 스레드 생성)와 이를 이용하여 DD / DT를 설정하고 여러 작업들을 동시에 실행하면서 반응속도가 중요한 전자 하모니카를 구현할 수 있었고 Device Driver와 Device Tree를 사용하여 설정하는 방법을 배웠습니다. 


---



