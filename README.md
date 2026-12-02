# ffb-firmware

FFB Game의 포스 피드백 핸들과 페달용 아두이노 펌웨어예요. 게임 쪽 짝은 ffb-game의 `scripts/arduino_link.gd`예요.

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
- STATE는 1ms마다 보내요. 한 번에 13바이트라 선 위에서 0.13ms 걸려요. 예전 글자 방식은 4ms마다 17~23바이트를 115200bps로 보내 1.5~2ms 걸렸어요.
- STATE에 FORCE 순번을 돌려보내요. 게임은 이 값으로 왕복 지연을 재서 HUD에 보여 줘요.
- 200ms 동안 FORCE가 안 오면 모터를 꺼요.
- 깨진 프레임은 CRC로 걸러 내고 다음 0xA5부터 다시 읽어요.

예시 바이트(16진수):

```
STATE  엔코더 1200, 가속 500, 브레이크 100, 버튼 1, 순번 7   A501B0040000F4016400010735
FORCE  순번 7, 힘 16384                                    A502070040FD
CENTER                                                     A50309
```

## 배선(기본값)

| 부품 | 핀 |
|---|---|
| 쿼드러처 엔코더 A, B | D2, D3 |
| 가속, 브레이크 가변 저항 | A0, A1 |
| 전후진 버튼(GND로) | D4 |
| BTS7960 RPWM, LPWM, EN | D5, D6, D7 |
| 엔코더 대신 가변 저항(`STEERING_POT`) | A2 |

핀은 흔한 자작 FFB 핸들 구성을 가정한 값이에요. 실제 배선에 맞춰 위쪽 상수를 바꿔요.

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

CRC, 프레임 만들기와 읽기, 잡음 속 프레임 찾기, 모터 PWM, 보고 주기, 송신 버퍼가 찼을 때 건너뛰기, CENTER, 감시 타이머를 확인해요.
