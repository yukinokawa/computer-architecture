# MIPS Assembler

MIPS assembly 파일(`.s`)을 읽어 machine code를 나타내는 이진 문자열 파일(`.o`)로 바꾸는 2-pass assembler입니다. 과제에서 제공한 skeleton code를 바탕으로 직접 구현했으며, C99와 표준 라이브러리만 사용했습니다.

## 실행 방법

```bash
make                            # runfile 빌드
./runfile tests/la_expansion.s  # tests/la_expansion.o 생성
make test                       # 테스트 실행
```

## 지원 범위

| 구분 | 명령어 |
|:---|:---|
| R-format | `add` `sub` `and` `or` `nor` `slt` `sll` `srl` `jr` |
| I-format | `addi` `slti` `andi` `ori` `lui` `lw` `sw` `beq` `bne` |
| J-format | `j` `jal` |
| Pseudo instruction | `la` |
| Directive | `.data` `.text` `.word` |

레지스터는 `$0`부터 `$31`까지의 번호로 쓰고, 숫자는 10진수와 16진수(`0x`)를 지원합니다. `#` 뒤의 주석과 빈 줄은 무시합니다.

## 동작 과정

```mermaid
flowchart LR
    A["소스 읽기<br>주석과 공백 제거"] --> B["1st pass<br>label 주소 수집"]
    B --> C["2nd pass<br>명령어 encoding"]
    C --> D["이진 문자열 출력"]
    B -. symbol table .-> C
```

### 1. 두 번 읽는 이유

`beq $8, $0, done`처럼 뒤에 나오는 label을 참조하면, 그 줄을 읽는 시점에는 `done`의 주소를 알 수 없습니다. 그래서 첫 번째 pass에서 모든 label의 주소를 symbol table에 저장하고, 두 번째 pass에서 이 주소로 명령어를 encoding합니다.

### 2. `la` 확장

`la`는 실제 MIPS 명령어가 아니므로 `lui`와 `ori`로 바꿉니다. 주소의 하위 16-bit가 0이면 `ori`를 생략합니다.

| 주소 | 변환 결과 | 크기 |
|:---|:---|:---|
| `0x10000000` | `lui $2, 0x1000` | 4 bytes |
| `0x10000004` | `lui $2, 0x1000`<br>`ori $2, $2, 0x0004` | 8 bytes |

`la`의 크기에 따라 뒤에 있는 label의 주소가 달라집니다. 첫 번째 pass에서도 같은 규칙으로 크기를 계산하고, 두 번째 pass가 끝나면 두 pass의 크기가 같은지 검사합니다.

### 3. Branch와 jump 주소

| 명령어 | 계산식 | 기준 |
|:---|:---|:---|
| `beq` `bne` | `(target - (PC + 4)) / 4` | 다음 명령어로부터 떨어진 거리 |
| `j` `jal` | `target >> 2`의 하위 26-bit | label의 절대 주소 |

## 출력 형식

줄바꿈 없이 32-bit씩 이어서 출력합니다. text section은 `0x00400000`, data section은 `0x10000000`에서 시작합니다.

```text
[text section 크기][data section 크기][명령어 ...][data 초깃값 ...]
```

예를 들어 `add $8, $9, $10`은 다음과 같이 변환됩니다.

```text
000000 01001 01010 01000 00000 100000
opcode rs    rt    rd    shamt funct
```

## 테스트

| 파일 | 확인하는 내용 |
|:---|:---|
| `r_type.s` | R-format 명령어의 필드 배치 |
| `i_type.s` | 음수와 16진수 immediate |
| `control_flow.s` | 앞뒤 방향의 branch와 jump |
| `la_expansion.s` | `la` 확장에 따른 label 주소 변화 |

과제에서 공개한 샘플 5개도 모두 통과했습니다.

## 제한 사항

- immediate와 shift 값의 범위를 검사하지 않고 필드 크기에 맞춰 상위 비트를 버립니다.
- `010`처럼 0으로 시작하는 숫자는 8진수로 읽습니다.
- label 이름과 `:` 사이에는 공백을 둘 수 없습니다.
