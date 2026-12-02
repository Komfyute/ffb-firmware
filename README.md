# ffb-firmware

FFB Game의 포스 피드백 핸들 펌웨어예요. 모터는 Cytron MD20A로 돌리고, 핸들과 두 페달의 각도는 AS5600 세 개의 아날로그 출력(OUT)으로 읽어요. 게임 쪽 짝은 ffb-game의 `scripts/arduino_link.gd`예요.

AS5600은 I2C 주소가 하나로 고정이라 멀티플렉서 없이는 여러 개를 I2C로 읽을 수 없어요. 그래서 OUT 핀을 analogRead로 읽어요.

## 통신

숫자를 글자로 바꾸지 않고 바이트 그대로 보내요. 모든 프레임은 아래 모양이에요.

```
0xA5  종류  값...  CRC
```

CRC는 CRC-8/SMBUS(다항식 0x07, 시작값 0)로 종류와 값 바이트에 대해 계산해요. 여러 바이트 값은 리틀 엔디언이에요.

| 종류 | 방향 | 크기 | 값 |
|---|---|---|---|
| 0x01 STATE | 아두이노에서 PC | 13바이트 | int32 핸들 카운트(센서 한 바퀴 1024), uint16 가속 페달 ADC, uint16 브레이크 ADC, uint8 버튼, uint8 마지막으로 받은 FORCE 순번 |
| 0x02 FORCE | PC에서 아두이노 | 6바이트 | uint8 순번, int16 힘(-32767..32767, 양수 = 시계 방향) |
| 0x03 CENTER | PC에서 아두이노 | 3바이트 | 지금 핸들 위치를 가운데로 |

- 속도는 1,000,000bps예요. 16MHz AVR에서 오차가 0%인 속도예요. 바꾸려면 `BAUD_RATE`와 게임의 `ArduinoLink.baud_rate`를 같이 바꿔요.
- STATE는 1ms마다 보내요. 버튼은 아직 없어서 0이에요.
- CENTER를 받으면 지금 핸들 위치를 0으로 잡아요. 전원을 켰을 때의 위치가 처음 가운데예요.
- 200ms 동안 FORCE가 안 오면 모터를 꺼요(PWM을 0으로).
- 깨진 프레임은 CRC로 걸러 내고 다음 0xA5부터 다시 읽어요.

예시 바이트(16진수):

```
STATE  핸들 1200, 가속 500, 브레이크 100, 버튼 1, 순번 7     A501B0040000F4016400010735
FORCE  순번 7, 힘 16384                                    A502070040FD
CENTER                                                     A50309
```

## 배선

| 부품 | 아두이노 |
|---|---|
| MD20A PWM | D3 |
| MD20A DIR | D4 |
| MD20A GND | GND |
| 핸들 AS5600 OUT | A0 |
| 가속 페달 AS5600 OUT | A1 |
| 브레이크 페달 AS5600 OUT | A2 |

- AS5600마다 VCC 5V와 GND를 잇고, DIR 핀은 GND나 VCC에 꼭 이어요. DIR은 각도가 커지는 방향을 정하고, 떠 있으면 값이 흔들려요.
- AS5600 기본 출력은 한 바퀴에 0V에서 VCC까지라서 analogRead로 한 바퀴가 1024카운트예요(약 0.35도).
- 모터는 MD20A의 MA, MB에, 모터 전원(6~30V)은 MD20A의 전원 단자에 따로 연결해요.
- MD20A 동작: PWM이 LOW면 브레이크(MA, MB 둘 다 LOW), PWM이 HIGH일 때 DIR LOW면 MA가 HIGH, DIR HIGH면 MB가 HIGH예요.
- 힘이 양수(시계 방향)면 DIR HIGH예요. 핸들이 반대로 돌면 `MOTOR_INVERT`를 true로 바꾸거나 MA, MB 선을 바꿔요. 게임의 `ArduinoLink.invert_force`로 바꿔도 돼요.
- 힘 0일 때 MD20A는 브레이크 상태라 모터 단자가 짧게 이어져요. 손으로 돌리면 조금 묵직하게 느껴질 수 있어요.

## AS5600 읽기

- 핸들: 1ms마다 한 번 읽어요. 두 번 읽은 값 차이가 반 바퀴(512)보다 크면 센서의 0점을 지난 것으로 보고 바퀴 수를 이어서 세요. 그래서 핸들이 여러 바퀴 돌아도 카운트가 끊기지 않아요.
- 0점을 지나는 순간 출력이 0V와 VCC 사이를 오가는 도중에 읽히면 엉뚱한 값이 나올 수 있어요. 그래서 한 번에 64카운트(약 22도)보다 크게 변한 값은 버려요. 같은 값이 3번 넘게 이어지면 진짜로 보고 받아들여요.
- 페달: 0~1023 값을 그대로 보내고, 게임의 `throttle_raw_min/max`, `brake_raw_min/max`로 눌린 정도를 계산해요. 페달이 움직이는 범위가 센서의 0점(1023에서 0으로 넘어가는 곳)을 지나면 값이 튀어요. 그럴 때는 `THROTTLE_OFFSET`, `BRAKE_OFFSET`을 더해서 0점을 범위 밖으로 옮겨요.
- 게임의 `ArduinoLink.counts_per_degree`는 센서가 핸들 축에 바로 붙어 있으면 1024 / 360 = 2.844예요. 기어나 벨트로 감속하면 감속비를 곱해요.

## 지연을 더 줄이려면

- FTDI 칩(VID 0403) 보드는 윈도우 드라이버의 Latency Timer 기본값이 16ms예요. 장치 관리자의 포트 고급 설정에서 1ms로 낮춰요.
- Leonardo, Pro Micro처럼 USB가 칩에 들어 있는 보드는 USB 변환 칩을 거치지 않아요.

## 시험

PC에서 프로토콜과 스케치 동작을 시험해요. `test/arduino_stub.h`가 아두이노 함수를 흉내 내요.

```
cd test
cl /nologo /EHsc /W4 firmware_test.cpp && firmware_test.exe      (Visual Studio 개발자 명령 프롬프트)
g++ -Wall -Wextra -o firmware_test firmware_test.cpp && ./firmware_test
```

CRC, 프레임 만들기와 읽기, 잡음 속 프레임 찾기를 확인해요. 스케치는 STATE 내용과 FORCE 순번, 보고 주기, 핸들이 센서 0점을 양쪽으로 지날 때와 여러 바퀴 돌 때의 카운트, 튀는 값 버리기, CENTER, 페달 오프셋, 송신 버퍼가 찼을 때 건너뛰기, 힘에 따른 DIR과 PWM, 깨진 프레임 무시, 감시 타이머를 확인해요.
