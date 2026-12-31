# la expands to one or two instructions, which shifts later labels
	.data
first:	.word	10
array:	.word	-1, 0xffffffff, 7
last:	.word	0x12345678
	.text
main:
	la	$2, first	# lui only
	la	$3, array	# lui + ori
	la	$4, last
	beq	$2, $3, end
	lw	$5, 0($4)
end:
	jr	$31
