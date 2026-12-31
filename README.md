# Computer Architecture

컴퓨터아키텍처의 명령어 encoding과 cache 동작을 C로 구현한 프로젝트 모음입니다.

| 프로젝트 | 내용 | 언어 |
|:---|:---|:---|
| [MIPS Assembler](./mips-assembler) | MIPS assembly를 32-bit machine code로 바꾸는 2-pass assembler | C |
| [Cache Simulator](./cache-simulator) | LRU, FIFO, LFU의 miss rate와 write-back 횟수를 비교하는 L1 cache simulator | C |

## 프로젝트 소개

### MIPS Assembler

뒤에 나오는 label을 참조하는 명령어는 그 줄을 읽는 시점에 label의 주소를 알 수 없습니다. 이 문제를 소스를 두 번 읽는 방식으로 해결했습니다.

- 첫 번째 pass에서 label의 주소를 모으고, 두 번째 pass에서 명령어를 32-bit machine code로 바꿉니다.
- `la`는 주소에 따라 4 bytes 또는 8 bytes가 됩니다. 이 크기까지 반영해 뒤에 있는 label의 주소를 계산합니다.
- MIPS 명령어 20개와 pseudo instruction `la`를 지원합니다.

변환 예시와 출력 형식은 [MIPS Assembler README](./mips-assembler/README.md)에 있습니다.

### Cache Simulator

메모리 접근 기록(trace)을 읽어 cache size, block size, associativity를 조합한 140가지 구성의 miss rate와 write-back 횟수를 한 번에 계산합니다.

아래는 메모리 접근 733,288회가 담긴 trace를 16 KB, 32-byte block, 8-way D-cache로 실행한 결과입니다.

| 정책 | Miss rate | Write-back 횟수 |
|:---|:---:|:---:|
| LRU | 0.4743 | 44,489 |
| FIFO | 0.5480 | 59,037 |
| LFU | **0.4227** | **34,147** |

이 조건에서는 LFU가 두 항목 모두 가장 좋았습니다. 접근 패턴이 바뀌면 유리한 정책도 달라질 수 있습니다.

Associativity별 결과와 분석은 [Cache Simulator README](./cache-simulator/README.md)에 있습니다.

## 실행 방법

`gcc`와 `make`가 필요합니다. 두 프로젝트는 서로 독립적이므로 따로 빌드합니다.

```bash
git clone https://github.com/yukinokawa/computer-architecture.git
cd computer-architecture

make -C mips-assembler test    # 빌드 후 테스트 4개 실행
make -C cache-simulator test   # 빌드 후 테스트 6개 실행
```

테스트마다 `PASS` 또는 `FAIL`을 출력합니다.

## 폴더 구조

```text
computer-architecture/
├── mips-assembler/
│   ├── main.c       # assembler 소스 코드
│   ├── Makefile
│   └── tests/       # 입력(.s)과 기대 출력(.expected)
└── cache-simulator/
    ├── main.c       # simulator 소스 코드
    ├── Makefile
    ├── images/      # 결과 그래프
    └── tests/       # trace(.txt)와 정책별 기대 출력(.expected)
```
