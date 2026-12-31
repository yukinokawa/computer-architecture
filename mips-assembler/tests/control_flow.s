# forward and backward references for branches and jumps
	.data
	.text
main:
	addi	$8, $0, 3
loop:
	beq	$8, $0, done	# forward branch
	addi	$8, $8, -1

	bne	$8, $0, loop	# backward branch
	jal	func
	j	main
func:
	jr	$31
done:
	j	done
