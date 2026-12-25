.section .text

.global helix_malloc
.type helix_malloc, @function
helix_malloc:
    jmp malloc
.size helix_malloc, .-helix_malloc

.global helix_free
.type helix_free, @function
helix_free:
    jmp free
.size helix_free, .-helix_free

.section .note.GNU-stack,"",@progbits
