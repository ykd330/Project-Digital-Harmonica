# 초음파 센서 및 버저 연주 프로젝트 상위 설계서  

## 목표1. 버저 연주
> 초음파 센서의 거리 측정 기능을 이용해 멜로디언과 같이 물체와의 거리에 따라 다른 음을 버저에 출력한다.<br>
> 버튼과 초음파 센서의 거리 값을 통해 기준 거리를 맞출 수 있도록 하며 LED[ GREEN(기준 만족), RED(기준 불만족) ] + BUS_EXT board 로 기준 거리를 찾도록 한다.<br>

> -> ./appdata MUSIC LIST 입력 시 노래 목록 출력<br>
> -> ./appdata MUSIC [num] 입력 시 노래 출력<br>
> -> ./appdata Free On 입력 시 초음파 센서에 측정된 거리에 따라 버저 음을 출력하도록 한다<br>
> -> -> 거리 측정은 250ms를 기준으로 평균을 낸 값을 사용<br>
> -> -> 2cm 공간에 하나의 음계를 배치한다. -> 약 50cm 거리 사용<br>
> -> -> 반복문으로 Free Off가 입력 될 때까지 유지한다.<br>
> -> -> 버저음은 버튼을 누르고 있는 동안에만 출력되고 버튼을 누르지 않으면 출력되지 않는다<br>
> -> -> 타이머를 사용하고 타이머 핸들러가 호출될 때 거리 값으로 음계를 바꾼다.<br>
> -> ./appdata Free Off시 타이머를 비활성화 한다<br>
> -> ./appdata {MUSIC NAME} {percent}를 입력하면 percent만큼 노래가 연주된다. - 배열 저장 시 0번에 배열의 크기를 저장해둠.<br>
> -> -> 노래 연주하는 동안 EXT_BUS를 통해 진행 상황을 LED로 표시한다.<br>
> 사용할 버저 음계<br>

-> 구현해야 할 기능 1. MUSIC<br>
-> MUSIC LIST 입력 시 list 출력<br>
-> MUSIC [num] 입력 시 노래 출력<br>

-> 구현해야 할 기능 2. Free<br>
-> On 시<br>
-> 평균 값으로 평균 측정 거리를 계산한다.<br>
-> 각 거리에 맞는 음계를 매핑한다.<br>
-> Off 신호가 입력될 때 까지 이 작업을 반복한다.<br>
-> 각 작업은 스레드로 나누어서 작업하며 off 신호 입력 시 스레드가 종료되도록 한다.<br>
-> sampling freq = 50ms/s | EA = 5<br>
-> his = 2 ~ 4 mm<br>
-> debsam | EA = 2<br>
```c
typedef struct {
    const char *name;
    uint16_t freq_hz;
} note_freq_t;

/* C4 (262 Hz) ~ B5 (988 Hz), 12평균율 정수 근사값 */
static const note_freq_t c4_to_b5_notes[] = {
	{ "rest", 0  },
    { "C4",  262 },
    { "CS4", 277 },
    { "D4",  294 },
    { "DS4", 311 },
    { "E4",  330 },
    { "F4",  349 },
    { "FS4", 370 },
    { "G4",  392 },
    { "GS4", 415 },
    { "A4",  440 },
    { "AS4", 466 },
    { "B4",  494 },

    { "C5",  523 },
    { "CS5", 554 },
    { "D5",  587 },
    { "DS5", 622 },
    { "E5",  659 },
    { "F5",  698 },
    { "FS5", 740 },
    { "G5",  784 },
    { "GS5", 831 },
    { "A5",  880 },
    { "AS5", 932 },
    { "B5",  988 },
};
```
```c
static const uint16_t scale_hz[NOTE_COUNT] = {
    262, 277, 294, 311, 330, 349, 370, 392, 415, 440, 466, 494,
    523, 554, 587, 622, 659, 698, 740, 784, 831, 880, 932, 988
};
```


## 목표 2. DDR 게임
> 버저로 재생되는 음에 맞는 거리를 사용자가 찾도록 한다.<br>
> BUS_EXT board를 활용해서 음악 연주 길이 수준을 표시한다.<br>
> -> ./appdata DDR {time}을 입력 시 DDR 게임이 실행된다. time은 제한 시간<br>
> -> -> DDR 게임 시작 시 terminal에 거리를 측정하기 위한 텍스트가 표시되고 기준 거리를 만족한 채 2초를 유지하면 게임을 시작할 수 있다.<br>
> -> -> rand 함수를 통해 난수를 만들어 14개의 음계중 하나를 랜덤으로 선택한다.<br>
> -> -> 제한 시간은 time만큼이며 time의 최소 값은 600ms, 최대 값은 5s이다.<br>
> -> -> 제한 시간 내에 적절한 거리 값을 만족하지 못할 경우 실패 횟수가 증가, 만족할 경우 성공 횟수가 증가, 성공 시 제한 시간이 끝나지 않았더라도 다음 음계로 진행한다.<br>
> -> -> 측정 사이의 간격은150s이며 측정 시 적절한 거리 값이 연속으로 2번 나오면 성공으로 처리한다.<br>
> -> ./appdata MDDR start를 입력 시 14음계로 출력되는 음악에 맞춰 거리를 맞추는 게임을 할 수 있다.<br>
> -> -> 버저음이 끝날 때 거리를 측정하여 성공 / 실패를 카운트 하고 음악이 끝나면 이 값을 출력한다.<br>

-> 구현해야할 기능 3
-> 

스레드 1 : 초음파 센서

스레드 2 : 버저 제어

스레드 3 : 키 제어
1. 음악 재생 중일 때 버튼 누르면 즉시 종료
2. 게임 진행 중 버튼 누르면 즉시 종료
3. 
스레드 4 : LED 제어


LED
static void led_init(void)
{
	int i;
	for(i = 1; i <= LED_GPIO_PINS[0]; i++){
		iowrite32((0x1 << LED_GPIO_PINS[i]), (void *)(rio_base + RIO_CLR_OUT));
		iowrite32((0x1 << LED_GPIO_PINS[i]), (void *)(rio_base + RIO_SET_OE));
		iowrite32((ioread32((void *)(io_base + IO_GPIOn_CTRL(LED_GPIO_PINS[i]))) & ~((0xf << 12) | (0x1f << 0))) | (0x5 << 0), (void *)(io_base + IO_GPIOn_CTRL(LED_GPIO_PINS[i])));
		iowrite32((ioread32((void *)(pads_base + PADS_GPIOn(LED_GPIO_PINS[i]))) & ~(0x1 << 7)) | (0x1 << 6), (void *)(pads_base + PADS_GPIOn(LED_GPIO_PINS[i])));
	}
}

static void led_on(int pin)
{
	if((pin < 15) && (pin > 0))
		iowrite32((0x1 << LED_GPIO_PINS[pin]), (void *)(rio_base + RIO_SET_OUT));
}

static void led_off(int pin)
{
	if((pin < 15) && (pin > 0))
		iowrite32((0x1 << LED_GPIO_PINS[pin]), (void *)(rio_base + RIO_CLR_OUT));
}

