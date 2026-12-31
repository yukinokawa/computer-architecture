# MIPS Assembler

MIPS assembly 파일(`.s`)을 읽어 machine code를 나타내는 이진 문자열 파일(`.o`)로 바꾸는 2-pass assembler입니다.

## 실행 방법

`gcc`와 `make`가 필요합니다.

```bash
make                            # runfile 빌드
./runfile tests/la_expansion.s  # tests/la_expansion.o 생성
make test                       # 테스트 실행
make clean                      # 빌드 결과와 .o 파일 삭제
```

출력 파일은 입력 파일과 같은 폴더에 생깁니다.

## 변환 예시

```asm
	.data
value:	.word	7
	.text
main:
	la	$8, value
	lw	$9, 0($8)
	beq	$9, $0, done
	addi	$9, $9, -1
done:
	jr	$31
```

실제 출력은 줄바꿈 없는 이진 문자열입니다. 아래 표는 이 문자열을 32-bit씩 나누고 16진수를 함께 적은 것입니다.

| 출력 | 16진수 | 의미 |
|:---|:---|:---|
| `00000000000000000000000000010100` | `0x00000014` | text section 크기, 20 bytes |
| `00000000000000000000000000000100` | `0x00000004` | data section 크기, 4 bytes |
| `00111100000010000001000000000000` | `0x3c081000` | `la $8, value` → `lui $8, 0x1000` |
| `10001101000010010000000000000000` | `0x8d090000` | `lw $9, 0($8)` |
| `00010001001000000000000000000001` | `0x11200001` | `beq $9, $0, done` |
| `00100001001010011111111111111111` | `0x2129ffff` | `addi $9, $9, -1` |
| `00000011111000000000000000001000` | `0x03e00008` | `jr $31` |
| `00000000000000000000000000000111` | `0x00000007` | `value`의 초깃값 |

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

| 단계 | `main.c`의 함수 |
|:---|:---|
| 소스 읽기 | `read_source` |
| 1st pass | `first_pass` |
| 2nd pass | `second_pass`, `encode_instruction` |
| 출력 | `main`, `print_bin32` |

### 1. 두 번 읽는 이유

`beq $8, $0, done`처럼 뒤에 나오는 label을 참조하면, 그 줄을 읽는 시점에는 `done`의 주소를 알 수 없습니다. 그래서 첫 번째 pass에서 모든 label의 주소를 symbol table에 저장하고, 두 번째 pass에서 이 주소로 명령어를 encoding합니다.

### 2. `la` 확장

`la`는 실제 MIPS 명령어가 아니므로 `lui`와 `ori`로 바꿉니다. 주소의 하위 16-bit가 0이면 `ori`를 생략합니다.

| 주소 | 변환 결과 | 크기 |
|:---|:---|:---|
| `0x10000000` | `lui $2, 0x1000` | 4 bytes |
| `0x10000004` | `lui $2, 0x1000`<br>`ori $2, $2, 0x0004` | 8 bytes |

`la`의 크기에 따라 뒤에 있는 label의 주소가 달라집니다. 첫 번째 pass에서도 같은 규칙으로 크기를 계산하고, 두 번째 pass가 끝나면 두 pass의 크기가 같은지 검사합니다.

첫 번째 pass에서 `la`의 크기를 정하려면 data label의 주소를 이미 알고 있어야 합니다. 그래서 `la`가 참조하는 label은 그 `la`보다 앞에 있어야 합니다.

### 3. Branch와 jump 주소

| 명령어 | 계산식 | 기준 |
|:---|:---|:---|
| `beq` `bne` | `(target - (PC + 4)) / 4` | 다음 명령어로부터 떨어진 거리 |
| `j` `jal` | `target >> 2`의 하위 26-bit | label의 절대 주소 |

## 출력 형식

줄바꿈 없이 32-bit씩 이어서 출력합니다. text section은 `0x00400000`, data section은 `0x10000000`에서 시작합니다. 확장자는 `.o`지만 ELF object file이 아니라 `0`과 `1`로 이루어진 텍스트 파일입니다.

```text
[text section 크기][data section 크기][명령어 ...][data 초깃값 ...]
```

예를 들어 `add $8, $9, $10`은 다음과 같이 변환합니다.

```text
000000 01001 01010 01000 00000 100000
opcode rs    rt    rd    shamt funct
```

## 오류 처리

잘못된 입력을 만나면 `stderr`에 원인을 출력하고 종료 코드 1로 끝냅니다. 이때 출력 파일은 만들지 않습니다.

| 상황 | 메시지 예시 |
|:---|:---|
| 정의하지 않은 label | `Undefined label: nowhere` |
| 중복된 label | `Duplicate label: a` |
| 지원하지 않는 명령어 | `Unsupported instruction: mult` |
| 잘못된 레지스터 | `Invalid register: $t0` |
| operand 개수 오류 | `Invalid add operands` |

## 테스트

`make test`는 `tests`의 각 `.s` 파일을 변환하고 결과를 `.expected` 파일과 비교합니다.

| 파일 | 확인하는 내용 |
|:---|:---|
| `r_type.s` | R-format 명령어의 필드 배치 |
| `i_type.s` | 음수와 16진수 immediate |
| `control_flow.s` | 앞뒤 방향의 branch와 jump |
| `la_expansion.s` | `la` 확장에 따른 label 주소 변화 |

위 테스트 4개를 모두 통과합니다. 저장소에 포함하지 않은 별도의 샘플 5개도 모두 통과했습니다.

## 제한 사항

**문법**

- `$t0`, `$sp` 같은 레지스터 이름은 지원하지 않습니다.
- `.globl`, `.asciiz`, `.space` 등 다른 directive는 지원하지 않습니다.
- `la`는 앞에서 정의한 data label만 참조할 수 있습니다.
- label 이름과 `:` 사이에는 공백을 둘 수 없습니다.
- `010`처럼 0으로 시작하는 숫자는 8진수로 읽습니다.

**값과 크기**

- immediate와 shift 값의 범위를 검사하지 않고 필드 크기에 맞춰 상위 비트를 버립니다.
- 한 줄은 주석을 포함해 511 bytes까지 쓸 수 있습니다. 이보다 길면 나머지를 새로운 줄로 읽으므로 결과가 잘못될 수 있습니다.
- 주석과 빈 줄을 뺀 소스 4,096줄, label 1,024개, text와 data 각각 4,096 words까지 처리합니다.
