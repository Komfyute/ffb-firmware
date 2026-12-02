# ffb-firmware

FFB Game의 포스 피드백 핸들 모터를 Cytron MD20A 모터 드라이버로 돌리는 아두이노 펌웨어예요. 게임 쪽 짝은 ffb-game의 `scripts/arduino_link.gd`예요.

지금은 게임에서 MD20A로 가는 방향만 있어요. 엔코더와 페달은 아직 읽지 않고 STATE도 보내지 않아요. STATE가 없으면 게임은 키보드 조향을 그대로 쓰면서 물리 틱마다(120Hz) FORCE를 보내요.

## 통신

숫자를 글자로 바꾸지 않고 바이트 그대로 보내요. 모든 프레임은 아래 모양이에요.

```
0xA5  종류  값...  CRC
```

CRC는 CRC-8/SMBUS(다항식 0x07, 시작값 0)로 종류와 값 바이트에 대해 계산해요. 여러 바이트 값은 리틀 엔디언이에요.

| 종류 | 방향 | 크기 | 값 |
|---|---|---|---|
| 0x01 STATE | 아두이노에서 PC | 13바이트 | int32 엔코더 카운트, uint16 가속 페달 ADC, uint16 브레이크 ADC, uint8 버튼, uint8 마지막으로 받은 FORCE 순번 |
| 0x02 FORCE | PC에서 아두이노 | 6바이트 | uint8 순번, int16 힘(-32767..32767, 양수 = 시계 방향) |
| 0x03 CENTER | PC에서 아두이노 | 3바이트 | 지금 핸들 위치를 가운데로 |

- 속도는 1,000,000bps예요. 16MHz AVR에서 오차가 0%인 속도예요. 바꾸려면 `BAUD_RATE`와 게임의 `ArduinoLink.baud_rate`를 같이 바꿔요.
- STATE 규약은 엔코더를 붙일 때 쓰려고 `protocol.h`에 남겨 두었어요. CENTER는 받아도 지금은 무시해요.
- 200ms 동안 FORCE가 안 오면 모터를 꺼요(PWM을 0으로).
- 깨진 프레임은 CRC로 걸러 내고 다음 0xA5부터 다시 읽어요.

예시 바이트(16진수):

```
STATE  엔코더 1200, 가속 500, 브레이크 100, 버튼 1, 순번 7   A501B0040000F4016400010735
FORCE  순번 7, 힘 16384                                    A502070040FD
CENTER                                                     A50309
```

## 배선(MD20A)

| MD20A | 아두이노 |
|---|---|
| PWM | D9 |
| DIR | D8 |
| GND | GND |

- 모터는 MD20A의 MA, MB에, 모터 전원(6~30V)은 MD20A의 전원 단자에 따로 연결해요.
- MD20A 동작: PWM이 LOW면 브레이크(MA, MB 둘 다 LOW), PWM이 HIGH일 때 DIR LOW면 MA가 HIGH, DIR HIGH면 MB가 HIGH예요.
- Uno, Nano(ATmega328P)에서는 Timer1로 D9에 20kHz PWM(0~799, 800단계)을 내요. MD20A가 받는 최대 주파수이고 사람 귀에 안 들려요. `analogWrite`를 쓰면 D9가 490Hz라 모터에서 소리가 나요. 다른 보드에서는 `analogWrite`(256단계)로 내요.
- 게임에서 힘이 양수면 시계 방향이에요. 핸들이 반대로 돌면 `MOTOR_INVERT`를 true로 바꾸거나 MA, MB 선을 바꿔요. 게임의 `ArduinoLink.invert_force`로 바꿔도 돼요.
- 힘 0일 때 MD20A는 브레이크 상태라 모터 단자가 짧게 이어져요. 손으로 돌리면 조금 묵직하게 느껴질 수 있어요.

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

CRC, 프레임 만들기와 읽기, 잡음 속 프레임 찾기, Timer1 20kHz 설정, 힘에 따른 DIR과 듀티, 깨진 프레임 무시, 힘 0일 때 PWM 끄기, 감시 타이머를 확인해요. 시험은 Uno로 빌드한 것처럼 Timer1 레지스터를 흉내 내서 돌려요.
