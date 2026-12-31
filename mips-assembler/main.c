#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>


#define TEXT_BASE 0x00400000u
#define DATA_BASE 0x10000000u

#define MAX_SOURCE_LINES 4096
#define MAX_LINE_LEN 512
#define MAX_SYMBOLS 1024
#define MAX_SYMBOL_LEN 128
#define MAX_TEXT_WORDS 4096
#define MAX_DATA_WORDS 4096


typedef enum {
	SECTION_NONE = 0,
	SECTION_DATA,
	SECTION_TEXT
} Section;

// symbol table entry: 라벨 이름, 실제 주소, 소속 섹션 저장
typedef struct {
	char name[MAX_SYMBOL_LEN];
	uint32_t address;
	Section section;
} Symbol;


// 2-pass 처리
static char input_lines[MAX_SOURCE_LINES][MAX_LINE_LEN];
static int input_line_count;

static Symbol symbols[MAX_SYMBOLS];
static int symbol_count;

static uint32_t text_words[MAX_TEXT_WORDS];
static int text_word_count;

static uint32_t data_words[MAX_DATA_WORDS];
static int data_word_count;

static int expected_text_word_count;
static int expected_data_word_count;

static FILE *output_fp;


// encoding 및 출력 관련 보조 함수
uint32_t encode_r(uint32_t rs, uint32_t rt, uint32_t rd, uint32_t shamt, uint32_t funct);
uint32_t encode_i(uint32_t op, uint32_t rs, uint32_t rt, uint32_t imm);
uint32_t encode_j(uint32_t op, uint32_t target);
uint32_t parse_reg(const char *s);
void print_bin32(uint32_t v);


static void fatal(const char *fmt, ...)
{
	va_list ap;

	va_start(ap, fmt);
	vfprintf(stderr, fmt, ap);
	va_end(ap);
    
	fputc('\n', stderr);
	exit(1);
}

// 문자열 양쪽 공백 제거
static void trim_space(char *s)
{
	size_t len;
	size_t start = 0;

	while (isspace((unsigned char)s[start])) {
		start++;
	}

	if (start > 0) memmove(s, s + start, strlen(s + start) + 1);

	len = strlen(s);
	while (len > 0 && isspace((unsigned char)s[len - 1])) {
		s[len - 1] = '\0';
		len--;
	}
}

// 주석 제거
static void clean_line(char *s)
{
	char *comment = strchr(s, '#');

	if (comment != NULL) *comment = '\0';

	trim_space(s);
}

static void lowercase_inplace(char *s)
{
	while (*s != '\0') {
		*s = (char)tolower((unsigned char)*s);
		s++;
	}
}

// 10진수 및 16진수 리터럴 처리
static long long parse_number(const char *s)
{
	char *end = NULL;
	long long value;

	if (s == NULL || *s == '\0') {
		fatal("Invalid numeric literal");
	}

	value = strtoll(s, &end, 0);
	if (end == s) {
		fatal("Invalid numeric literal: %s", s);
	}

	while (isspace((unsigned char)*end)) {
		end++;
	}

	if (*end != '\0') {
		fatal("Invalid numeric literal: %s", s);
	}

	return value;
}

// symbol table에서 이름으로 라벨 조회
static Symbol *lookup_symbol(const char *name)
{
	int i;

	for (i = 0; i < symbol_count; i++) {
		if (strcmp(symbols[i].name, name) == 0) {
			return &symbols[i];
		}
	}

	return NULL;
}

// first-pass에서 라벨을 심볼 테이블에 등록
static void add_symbol(const char *name, uint32_t address, Section section)
{
	size_t len;
	Symbol *existing;

	if (name == NULL || *name == '\0') {
		fatal("Empty label name");
	}

	existing = lookup_symbol(name);
	if (existing != NULL) {
		fatal("Duplicate label: %s", name);
	}

	if (symbol_count >= MAX_SYMBOLS) {
		fatal("Too many symbols");
	}

	len = strlen(name);
	if (len >= MAX_SYMBOL_LEN) {
		fatal("Label too long: %s", name);
	}

	strcpy(symbols[symbol_count].name, name);
	symbols[symbol_count].address = address;
	symbols[symbol_count].section = section;
	symbol_count++;
}

static char *parse_leading_labels(char *line, int record, Section section, uint32_t address)
{
	char *p = line;

	while (1) {
		char *token_end;

		while (isspace((unsigned char)*p)) {
			p++;
		}

		if (*p == '\0') {
			return p;
		}

		token_end = p;
		while (*token_end != '\0' && !isspace((unsigned char)*token_end) && *token_end != ':') {
			token_end++;
		}

		if (*token_end != ':') {
			return p;
		}

		*token_end = '\0';
		if (record) {
			add_symbol(p, address, section);
		}
		p = token_end + 1;
	}
}

// opcode와 나머지 operand 문자열 분리
static void split_opcode(char *line, char **opcode, char **rest)
{
	char *p = line;

	while (isspace((unsigned char)*p)) {
		p++;
	}

	*opcode = p;
	while (*p != '\0' && !isspace((unsigned char)*p)) {
		p++;
	}

	if (*p == '\0') {
		*rest = p;
		return;
	}

	*p = '\0';
	p++;
	while (isspace((unsigned char)*p)) {
		p++;
	}
	*rest = p;
}

static int split_operands(char *s, char *operands[], int max_operands)
{
	int count = 0;
	char *p = s;

	while (*p != '\0') {
		char *start;

		while (*p == ',' || isspace((unsigned char)*p)) {
			p++;
		}

		if (*p == '\0') {
			break;
		}

		if (count >= max_operands) {
			fatal("Too many operands");
		}

		start = p;
		while (*p != '\0' && *p != ',') {
			p++;
		}

		if (*p == ',') {
			*p = '\0';
			p++;
		}

		trim_space(start);
		operands[count++] = start;
	}

	return count;
}

static int parse_word_values(char *s, uint32_t values[], int max_values)
{
	int count = 0;
	char *p = s;

	while (*p != '\0') {
		char *start;
		char saved;

		while (*p == ',' || isspace((unsigned char)*p)) {
			p++;
		}

		if (*p == '\0') {
			break;
		}

		start = p;
		while (*p != '\0' && *p != ',' && !isspace((unsigned char)*p)) {
			p++;
		}

		saved = *p;
		*p = '\0';

		if (count >= max_values) {
			fatal("Too many .word values");
		}

		values[count++] = (uint32_t)parse_number(start);

		if (saved == '\0') {
			break;
		}

		p++;
	}

	if (count == 0) {
		fatal(".word requires at least one value");
	}

	return count;
}

// lw/sw의 offset(base) 형태 파싱
static void parse_mem_operand(char *operand, uint32_t *base_reg, uint32_t *offset)
{
	char *lparen = strchr(operand, '(');
	char *rparen = strrchr(operand, ')');

	if (lparen == NULL || rparen == NULL || rparen < lparen) {
		fatal("Invalid memory operand: %s", operand);
	}

	*lparen = '\0';
	*rparen = '\0';
	trim_space(operand);
	trim_space(lparen + 1);

	if (*operand == '\0') {
		*offset = 0;
	} else {
		*offset = (uint32_t)parse_number(operand);
	}

	*base_reg = parse_reg(lparen + 1);
}


// R-format 인코딩
uint32_t encode_r(uint32_t rs, uint32_t rt, uint32_t rd, uint32_t shamt, uint32_t funct)
{
	return (rs << 21) | (rt << 16) | (rd << 11) | (shamt << 6) | funct;
}

// I-format 인코딩
uint32_t encode_i(uint32_t op, uint32_t rs, uint32_t rt, uint32_t imm)
{
	return (op << 26) | (rs << 21) | (rt << 16) | (imm & 0xFFFFu);
}

// J-format 인코딩
uint32_t encode_j(uint32_t op, uint32_t target)
{
	return (op << 26) | (target & 0x03FFFFFFu);
}

// $0 ~ $31 형태 레지스터
uint32_t parse_reg(const char *s)
{
	char *end = NULL;
	long value;

	if (s == NULL || s[0] != '$') {
		fatal("Invalid register: %s", s == NULL ? "(null)" : s);
	}

	value = strtol(s + 1, &end, 10);
	if (end == s + 1 || *end != '\0' || value < 0 || value > 31) {
		fatal("Invalid register: %s", s);
	}

	return (uint32_t)value;
}


// 32비트 결과값을 이진수 문자열로 출력
void print_bin32(uint32_t v)
{
	int i;

	for (i = 31; i >= 0; i--) {
		fputc(((v >> i) & 1u) ? '1' : '0', output_fp);
	}
}

// text section 출력 버퍼에 word 추가
static void append_text_word(uint32_t word)
{
	if (text_word_count >= MAX_TEXT_WORDS) {
		fatal("Too many text words");
	}

	text_words[text_word_count++] = word;
}

// data section 출력 버퍼에 1 word 추가
static void append_data_word(uint32_t word)
{
	if (data_word_count >= MAX_DATA_WORDS) {
		fatal("Too many data words");
	}

	data_words[data_word_count++] = word;
}

static uint32_t current_address(Section section, uint32_t data_address, uint32_t text_address)
{
	if (section == SECTION_DATA) {
		return data_address;
	}
	if (section == SECTION_TEXT) {
		return text_address;
	}
	return 0;
}

static Symbol *require_symbol(const char *name)
{
	Symbol *symbol = lookup_symbol(name);

	if (symbol == NULL) {
		fatal("Undefined label: %s", name);
	}

	return symbol;
}

// 1-pass: 라벨 주소 수집 + text/data 크기 계산
static void first_pass(void)
{
	int i;
	Section section = SECTION_NONE;
	uint32_t data_address = DATA_BASE;
	uint32_t text_address = TEXT_BASE;

	for (i = 0; i < input_line_count; i++) {
		char line[MAX_LINE_LEN];
		char *body;
		char *opcode;
		char *rest;

		strcpy(line, input_lines[i]);
		body = parse_leading_labels(line, 1, section, current_address(section, data_address, text_address));
		trim_space(body);

		if (*body == '\0') {
			continue;
		}

		split_opcode(body, &opcode, &rest);
		lowercase_inplace(opcode);

		if (strcmp(opcode, ".data") == 0) {
			section = SECTION_DATA;
			continue;
		}

		if (strcmp(opcode, ".text") == 0) {
			section = SECTION_TEXT;
			continue;
		}

		if (section == SECTION_DATA) {
			uint32_t values[MAX_DATA_WORDS];
			int count;

			if (strcmp(opcode, ".word") != 0) {
				fatal("Unsupported data directive: %s", opcode);
			}

			count = parse_word_values(rest, values, MAX_DATA_WORDS);
			data_address += (uint32_t)(count * 4);
			continue;
		}

		if (section == SECTION_TEXT) {
			// pseudo instruction: la -> lui 또는 lui + ori
	if (strcmp(opcode, "la") == 0) {
				char *operands[2];
				int operand_count = split_operands(rest, operands, 2);
				Symbol *symbol;

				if (operand_count != 2) {
					fatal("Invalid la operands");
				}

				symbol = require_symbol(operands[1]);
				if (symbol->section != SECTION_DATA) {
					fatal("la only supports labels in .data: %s", operands[1]);
				}

				text_address += ((symbol->address & 0xFFFFu) == 0u) ? 4u : 8u;
			} else {
				text_address += 4u;
			}
			continue;
		}

		fatal("Code outside of .data/.text section");
	}

	expected_text_word_count = (int)((text_address - TEXT_BASE) / 4u);
	expected_data_word_count = (int)((data_address - DATA_BASE) / 4u);
}

// instruction을 32비트 machine code로 변환
static void encode_instruction(char *opcode, char *rest, uint32_t pc)
{
	char *operands[3];
	int operand_count;

	operand_count = split_operands(rest, operands, 3);

	if (strcmp(opcode, "add") == 0) {
		if (operand_count != 3) {
			fatal("Invalid add operands");
		}
		append_text_word(encode_r(parse_reg(operands[1]), parse_reg(operands[2]), parse_reg(operands[0]), 0, 0x20));
		return;
	}

	if (strcmp(opcode, "sub") == 0) {
		if (operand_count != 3) {
			fatal("Invalid sub operands");
		}
		append_text_word(encode_r(parse_reg(operands[1]), parse_reg(operands[2]), parse_reg(operands[0]), 0, 0x22));
		return;
	}

	if (strcmp(opcode, "and") == 0) {
		if (operand_count != 3) {
			fatal("Invalid and operands");
		}
		append_text_word(encode_r(parse_reg(operands[1]), parse_reg(operands[2]), parse_reg(operands[0]), 0, 0x24));
		return;
	}

	if (strcmp(opcode, "or") == 0) {
		if (operand_count != 3) {
			fatal("Invalid or operands");
		}
		append_text_word(encode_r(parse_reg(operands[1]), parse_reg(operands[2]), parse_reg(operands[0]), 0, 0x25));
		return;
	}

	if (strcmp(opcode, "nor") == 0) {
		if (operand_count != 3) {
			fatal("Invalid nor operands");
		}
		append_text_word(encode_r(parse_reg(operands[1]), parse_reg(operands[2]), parse_reg(operands[0]), 0, 0x27));
		return;
	}

	if (strcmp(opcode, "slt") == 0) {
		if (operand_count != 3) {
			fatal("Invalid slt operands");
		}
		append_text_word(encode_r(parse_reg(operands[1]), parse_reg(operands[2]), parse_reg(operands[0]), 0, 0x2A));
		return;
	}

	if (strcmp(opcode, "sll") == 0) {
		if (operand_count != 3) {
			fatal("Invalid sll operands");
		}
		append_text_word(encode_r(0, parse_reg(operands[1]), parse_reg(operands[0]), (uint32_t)parse_number(operands[2]) & 0x1Fu, 0x00));
		return;
	}

	if (strcmp(opcode, "srl") == 0) {
		if (operand_count != 3) {
			fatal("Invalid srl operands");
		}
		append_text_word(encode_r(0, parse_reg(operands[1]), parse_reg(operands[0]), (uint32_t)parse_number(operands[2]) & 0x1Fu, 0x02));
		return;
	}

	if (strcmp(opcode, "jr") == 0) {
		if (operand_count != 1) {
			fatal("Invalid jr operands");
		}
		append_text_word(encode_r(parse_reg(operands[0]), 0, 0, 0, 0x08));
		return;
	}

	if (strcmp(opcode, "addi") == 0) {
		if (operand_count != 3) {
			fatal("Invalid addi operands");
		}
		append_text_word(encode_i(0x08, parse_reg(operands[1]), parse_reg(operands[0]), (uint32_t)parse_number(operands[2])));
		return;
	}

	if (strcmp(opcode, "andi") == 0) {
		if (operand_count != 3) {
			fatal("Invalid andi operands");
		}
		append_text_word(encode_i(0x0C, parse_reg(operands[1]), parse_reg(operands[0]), (uint32_t)parse_number(operands[2])));
		return;
	}

	if (strcmp(opcode, "ori") == 0) {
		if (operand_count != 3) {
			fatal("Invalid ori operands");
		}
		append_text_word(encode_i(0x0D, parse_reg(operands[1]), parse_reg(operands[0]), (uint32_t)parse_number(operands[2])));
		return;
	}

	if (strcmp(opcode, "slti") == 0) {
		if (operand_count != 3) {
			fatal("Invalid slti operands");
		}
		append_text_word(encode_i(0x0A, parse_reg(operands[1]), parse_reg(operands[0]), (uint32_t)parse_number(operands[2])));
		return;
	}

	if (strcmp(opcode, "lui") == 0) {
		if (operand_count != 2) {
			fatal("Invalid lui operands");
		}
		append_text_word(encode_i(0x0F, 0, parse_reg(operands[0]), (uint32_t)parse_number(operands[1])));
		return;
	}

	if (strcmp(opcode, "lw") == 0 || strcmp(opcode, "sw") == 0) {
		uint32_t base_reg;
		uint32_t offset;
		uint32_t rt;
		uint32_t op = (strcmp(opcode, "lw") == 0) ? 0x23u : 0x2Bu;

		if (operand_count != 2) {
			fatal("Invalid %s operands", opcode);
		}

		rt = parse_reg(operands[0]);
		parse_mem_operand(operands[1], &base_reg, &offset);
		append_text_word(encode_i(op, base_reg, rt, offset));
		return;
	}

	// branch: 현재 PC 기준 상대 오프셋(word 단위) 계산
	if (strcmp(opcode, "beq") == 0 || strcmp(opcode, "bne") == 0) {
		Symbol *target;
		int32_t offset_words;
		uint32_t op = (strcmp(opcode, "beq") == 0) ? 0x04u : 0x05u;

		if (operand_count != 3) {
			fatal("Invalid %s operands", opcode);
		}

		target = require_symbol(operands[2]);
		if (target->section != SECTION_TEXT) {
			fatal("%s target must be in .text: %s", opcode, operands[2]);
		}
		offset_words = (int32_t)((int64_t)target->address - (int64_t)(pc + 4u)) / 4;
		append_text_word(encode_i(op, parse_reg(operands[0]), parse_reg(operands[1]), (uint32_t)offset_words));
		return;
	}

	// jump: target address를 2-bit 오른쪽으로 민 값의 하위 26비트를 사용
	if (strcmp(opcode, "j") == 0 || strcmp(opcode, "jal") == 0) {
		Symbol *target;
		uint32_t op = (strcmp(opcode, "j") == 0) ? 0x02u : 0x03u;

		if (operand_count != 1) {
			fatal("Invalid %s operands", opcode);
		}

		target = require_symbol(operands[0]);
		if (target->section != SECTION_TEXT) {
			fatal("%s target must be in .text: %s", opcode, operands[0]);
		}
		append_text_word(encode_j(op, target->address >> 2));
		return;
	}

	// pseudo instruction: la -> lui 또는 lui + ori
	if (strcmp(opcode, "la") == 0) {
		Symbol *target;
		uint32_t reg_num;
		uint32_t upper;
		uint32_t lower;

		if (operand_count != 2) {
			fatal("Invalid la operands");
		}

		target = require_symbol(operands[1]);
		if (target->section != SECTION_DATA) {
			fatal("la only supports labels in .data: %s", operands[1]);
		}

		reg_num = parse_reg(operands[0]);
		upper = (target->address >> 16) & 0xFFFFu;
		lower = target->address & 0xFFFFu;

		append_text_word(encode_i(0x0F, 0, reg_num, upper));
		if (lower != 0u) {
			append_text_word(encode_i(0x0D, reg_num, reg_num, lower));
		}
		return;
	}

	fatal("Unsupported instruction: %s", opcode);
}

// 2-pass: 실제 machine code / data 값 생성
static void second_pass(void)
{
	int i;
	Section section = SECTION_NONE;
	uint32_t pc = TEXT_BASE;

	text_word_count = 0;
	data_word_count = 0;

	for (i = 0; i < input_line_count; i++) {
		char line[MAX_LINE_LEN];
		char *body;
		char *opcode;
		char *rest;

		strcpy(line, input_lines[i]);
		body = parse_leading_labels(line, 0, section, 0);
		trim_space(body);

		if (*body == '\0') {
			continue;
		}

		split_opcode(body, &opcode, &rest);
		lowercase_inplace(opcode);

		if (strcmp(opcode, ".data") == 0) {
			section = SECTION_DATA;
			continue;
		}

		if (strcmp(opcode, ".text") == 0) {
			section = SECTION_TEXT;
			continue;
		}

		if (section == SECTION_DATA) {
			uint32_t values[MAX_DATA_WORDS];
			int count;
			int j;

			if (strcmp(opcode, ".word") != 0) {
				fatal("Unsupported data directive: %s", opcode);
			}

			count = parse_word_values(rest, values, MAX_DATA_WORDS);
			for (j = 0; j < count; j++) {
				append_data_word(values[j]);
			}
			continue;
		}

		if (section == SECTION_TEXT) {
			int before = text_word_count;

			encode_instruction(opcode, rest, pc);
			pc += (uint32_t)((text_word_count - before) * 4);
			continue;
		}

		fatal("Code outside of .data/.text section");
	}

	if (text_word_count != expected_text_word_count) {
		fatal("Internal text size mismatch");
	}

	if (data_word_count != expected_data_word_count) {
		fatal("Internal data size mismatch");
	}
}

static void read_source(FILE *in)
{
	char line[MAX_LINE_LEN];

	while (fgets(line, sizeof(line), in) != NULL) {
		clean_line(line);
		if (line[0] == '\0') {
			continue;
		}

		if (input_line_count >= MAX_SOURCE_LINES) {
			fatal("Too many source lines");
		}

		strcpy(input_lines[input_line_count++], line);
	}
}

static void build_output_path(const char *input_path, char *output_path, size_t output_size)
{
	size_t len = strlen(input_path);

	if (len + 1 > output_size) {
		fatal("Path too long");
	}

	strcpy(output_path, input_path);
	if (len >= 2 && output_path[len - 1] == 's' && output_path[len - 2] == '.') {
		output_path[len - 1] = 'o';
	} else if (len + 3 <= output_size) {
		output_path[len] = '.';
		output_path[len + 1] = 'o';
		output_path[len + 2] = '\0';
	} else {
		fatal("Path too long");
	}
}

int main(int argc, char *argv[])
{
	// 실행 흐름: 입력 읽기 -> 1-pass -> 2-pass -> 결과 파일 출력
	FILE *in;
	char output_path[MAX_LINE_LEN];
	int i;

	if (argc != 2) {
		printf("Usage: ./runfile <assembly file>\n");
		printf("Example) ./runfile ./sample_input/example1.s\n");
		return 0;
	}

	in = fopen(argv[1], "r");
	if (in == NULL) {
		fatal("File open Error!");
	}

	read_source(in);
	fclose(in);

	first_pass();
	second_pass();

	build_output_path(argv[1], output_path, sizeof(output_path));
	output_fp = fopen(output_path, "w");
	if (output_fp == NULL) {
		fatal("Output file open Error!");
	}

	print_bin32((uint32_t)(text_word_count * 4));
	print_bin32((uint32_t)(data_word_count * 4));

	for (i = 0; i < text_word_count; i++) {
		print_bin32(text_words[i]);
	}

	for (i = 0; i < data_word_count; i++) {
		print_bin32(data_words[i]);
	}

	fclose(output_fp);
	return 0;
}
