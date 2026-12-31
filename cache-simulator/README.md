# Cache Simulator

메모리 접근 기록(trace)을 읽어 L1 cache의 동작을 재현하고, 교체 정책 LRU, FIFO, LFU의 miss rate와 write-back 횟수를 비교하는 simulator입니다.

세 정책의 simulate 함수를 직접 구현했고, trace 읽기와 결과 출력은 제공된 skeleton code를 사용했습니다.

## 실행 방법

`gcc`와 `make`가 필요합니다.

```bash
make                                       # cacheSim.out 빌드
./cacheSim.out LRU tests/replacement.txt   # LRU, FIFO, LFU 중 하나를 선택
make test                                  # 테스트 실행
make clean                                 # 빌드 결과 삭제
```

정책 이름은 대문자와 소문자를 구분하지 않습니다.

## 입력 형식

한 줄이 메모리 접근 한 번입니다. 주소는 16진수로 씁니다.

```text
<순서> <종류> <주소>
1 2 4003a0
2 0 802660
```

| 종류 | 의미 | 접근하는 cache |
|:---:|:---|:---|
| `0` | Data read | D-cache |
| `1` | Data write | D-cache |
| `2` | Instruction fetch | I-cache |

## Cache 구성

한 번 실행하면 선택한 정책으로 아래의 모든 조합(140개)을 계산해 표로 출력합니다.

| 항목 | 값 |
|:---|:---|
| 구조 | I-cache와 D-cache를 분리한 L1 cache |
| Cache size | 1, 2, 4, 8, 16, 32, 64 KB |
| Block size | 8, 16, 32, 64, 128 bytes |
| Associativity | Direct-mapped, 2-way, 4-way, 8-way |
| D-cache 쓰기 방식 | Write-back, write-allocate |

## 실행 예시

`tests/replacement.txt`는 block A(`0x000`), B(`0x200`), C(`0x400`)를 `A B A C B C` 순서로 읽는 trace입니다. 아래는 LRU로 실행한 출력에서 D-cache, block size 8 bytes, cache size 1 KB와 2 KB 부분만 옮긴 것입니다.

```text
| D cache |   1024 |   2048 |
| Direct  | 0.5000 | 0.5000 |
| 2  Way  | 0.6667 | 0.5000 |
| 4  Way  | 0.5000 | 0.5000 |
| 8  Way  | 0.5000 | 0.5000 |
```

1 KB 2-way에서는 A, B, C가 모두 같은 set에 들어갑니다. 자리가 두 개뿐이라 6번 중 4번이 miss이고, miss rate는 `4 / 6 = 0.6667`입니다. 같은 조건에서 정책을 바꾸면 결과도 달라집니다.

| 정책 | A | B | A | C | B | C | Miss |
|:---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| LRU | miss | miss | hit | miss (B 교체) | miss (A 교체) | hit | 4회 |
| FIFO | miss | miss | hit | miss (A 교체) | hit | hit | 3회 |
| LFU | miss | miss | hit | miss (B 교체) | miss (C 교체) | miss (B 교체) | 5회 |

## 동작 과정

```mermaid
flowchart TD
    A["주소를 tag와 set index로 분리"] --> B{"set 안에 같은 tag가 있는가"}
    B -- hit --> C["정책 정보 갱신<br>쓰기라면 dirty로 표시"]
    B -- miss --> D{"set에 빈 자리가 있는가"}
    D -- 예 --> H["새 block 저장<br>쓰기라면 dirty로 표시"]
    D -- 아니요 --> E["정책에 따라 교체할 block 선택"]
    E --> F{"dirty block인가"}
    F -- 예 --> G["write-back 횟수 증가"]
    F -- 아니요 --> H
    G --> H
```

| 단계 | `main.c`의 함수 |
|:---|:---|
| Trace 읽기 | `read_trace` |
| Cache 동작 계산 | `simulate_lru`, `simulate_fifo`, `simulate_lfu` |
| 표 출력 | `print_results` |

### 1. 주소 분리

| 값 | 계산식 |
|:---|:---|
| Set 개수 | `cache size / (block size × associativity)` |
| Block address | `address / block size` |
| Set index | `block address % set 개수` |
| Tag | `block address / set 개수` |

### 2. 교체 정책

| 정책 | 정책용으로 저장하는 값 | hit일 때 | 교체 대상 |
|:---|:---|:---|:---|
| LRU | block별 마지막 사용 시각 | 사용 시각 갱신 | 가장 오래전에 사용한 block |
| FIFO | set별 다음 교체 위치 | 바꾸지 않음 | 가장 먼저 들어온 block |
| LFU | block별 사용 횟수와 마지막 사용 시각 | 사용 횟수와 시각 갱신 | 사용 횟수가 가장 적은 block |

LFU에서 사용 횟수가 같으면 가장 오래전에 사용한 block을 교체합니다. 새로 저장한 block의 사용 횟수는 1에서 시작합니다.

### 3. Write-back과 write-allocate

쓰기가 발생하면 cache의 block만 바꾸고 dirty로 표시합니다. 쓰기 miss일 때도 block을 먼저 cache에 저장합니다. Dirty block이 교체될 때 write-back 횟수를 1 늘립니다. I-cache에는 쓰기가 없으므로 항상 0입니다.

## 결과 분석

메모리 접근 733,288회가 담긴 trace를 cache size 16 KB, block size 32 bytes 조건에서 비교했습니다.

**D-cache miss rate**

| 정책 | Direct | 2-way | 4-way | 8-way |
|:---|:---:|:---:|:---:|:---:|
| LRU | 0.5455 | 0.5010 | 0.4768 | 0.4743 |
| FIFO | 0.5455 | 0.5415 | 0.5397 | 0.5480 |
| LFU | 0.5455 | 0.4388 | 0.4274 | **0.4227** |

**D-cache write-back 횟수**

| 정책 | Direct | 2-way | 4-way | 8-way |
|:---|:---:|:---:|:---:|:---:|
| LRU | 56,574 | 49,829 | 45,058 | 44,489 |
| FIFO | 56,574 | 57,159 | 57,573 | 59,037 |
| LFU | 56,574 | 36,775 | 34,894 | **34,147** |

| Miss rate | Write-back 횟수 |
|:---:|:---:|
| ![정책별 D-cache miss rate 그래프](./images/miss_rate.png) | ![정책별 D-cache write-back 횟수 그래프](./images/write_back.png) |

그래프의 세로축은 0에서 시작하지 않으므로 실제 차이보다 커 보일 수 있습니다.

- **LFU 8-way가 가장 좋았습니다.** LRU 8-way와 비교하면 miss rate는 0.0516(상대적으로 약 10.9%) 낮고, write-back 횟수는 약 23.2% 적었습니다. 이 trace는 일부 block에 접근이 몰려 있어, 자주 쓰는 block을 오래 남기는 LFU가 유리했습니다.
- **Associativity가 높다고 항상 좋아지지는 않았습니다.** FIFO 8-way는 miss rate와 write-back 횟수가 모두 direct-mapped보다 컸습니다. FIFO는 사용 기록을 반영하지 않아, 자주 쓰는 block도 먼저 들어왔다면 교체합니다.
- **Direct-mapped에서는 세 정책의 결과가 같습니다.** Set마다 block이 하나뿐이라 교체할 대상을 고를 수 없습니다.

이 결과는 위 trace와 조건에서만 성립합니다. 접근 패턴이 바뀌면 유리한 정책도 달라질 수 있습니다.

## 오류 처리

아래 상황에서는 `stderr`에 메시지를 출력하고 종료 코드 1로 끝냅니다.

| 상황 | 메시지 |
|:---|:---|
| 인자 개수가 맞지 않거나 지원하지 않는 정책 | `Usage: ./cacheSim.out <policy> <trace_file>`과 사용 예시 |
| Trace 파일을 열 수 없음 | `Error: cannot open trace file 'nofile'` |

## 테스트

`make test`는 `tests`의 각 trace를 세 정책으로 실행하고 출력을 `.expected` 파일과 비교합니다.

| 파일 | 확인하는 내용 |
|:---|:---|
| `replacement.txt` | 정책별 교체 대상 (위의 `A B A C B C` 예시) |
| `write_back.txt` | 쓰기 hit과 miss, dirty block의 write-back, I-cache와 D-cache 분리 |

위 테스트 6개를 모두 통과합니다. 별도의 샘플 12개도 모두 통과했습니다.

## 제한 사항

**Cache 모델**

- 접근 시간과 하위 메모리는 다루지 않습니다.
- Trace가 끝났을 때 cache에 남아 있는 dirty block은 write-back 횟수에 넣지 않습니다.
- 접근 크기를 입력받지 않으므로 한 번의 접근이 두 block에 걸치는 경우는 계산하지 않습니다.

**입력 검사**

- 숫자로 읽을 수 없는 값을 만나면 오류를 표시하지 않고 그 앞까지만 계산합니다.
- 한 줄에 값이 빠져 있으면 다음 줄의 값을 이어서 읽으므로 결과가 잘못될 수 있습니다.
- 종류가 `0`, `1`, `2`가 아닌 접근은 data read로 계산합니다.
- 빈 파일은 접근 0회로 처리하고 miss rate를 모두 `0.0000`으로 출력합니다.
