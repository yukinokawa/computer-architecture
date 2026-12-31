# I-format instructions with negative and hexadecimal immediates
	.data
	.text
main:
	addi	$8, $0, -1
	addi	$9, $0, 0x7fff
	slti	$10, $8, -32768
	andi	$11, $9, 0xff00
	ori	$12, $9, 65535
	lui	$13, 0x1000
	lw	$14, -4($13)
	sw	$14, 0x10($13)
