.code16
.intel_syntax noprefix
.global _start
_start:
  cli
  xor ax, ax
  mov ds, ax
  mov ss, ax
  mov sp, 0x7c00
  sti
  mov ax, 0x0013
  int 0x10
  mov ax, 0xa000
  mov es, ax
  xor di, di
  xor dx, dx
  mov cx, 200
row:
  push cx
  mov cx, 320
  mov ax, dx
  shr ax, 3
  add al, 16
  rep stosb
  inc dx
  pop cx
  loop row
  cli
  call wait_in
  mov al, 0xa8
  out 0x64, al
  call wait_in
  mov al, 0x20
  out 0x64, al
  call read_byte
  and al, 0xdd
  push ax
  call wait_in
  mov al, 0x60
  out 0x64, al
  call wait_in
  pop ax
  out 0x60, al
  call wait_in
  mov al, 0xd4
  out 0x64, al
  call wait_in
  mov al, 0xf4
  out 0x60, al
  call read_byte
  mov word ptr [xpos], 160
  mov word ptr [ypos], 100
  mov byte ptr [color], 15
loop_mouse:
  call draw
packet:
  in al, 0x64
  and al, 0x21
  cmp al, 0x21
  jne packet
  in al, 0x60
  test al, 8
  jz packet
  mov bl, al
  call read_byte
  cbw
  add word ptr [xpos], ax
  call read_byte
  cbw
  sub word ptr [ypos], ax
  mov ax, word ptr [xpos]
  test ax, ax
  jns x_positive
  xor ax, ax
x_positive:
  cmp ax, 315
  jle x_ok
  mov ax, 315
x_ok:
  mov word ptr [xpos], ax
  mov ax, word ptr [ypos]
  test ax, ax
  jns y_positive
  xor ax, ax
y_positive:
  cmp ax, 195
  jle y_ok
  mov ax, 195
y_ok:
  mov word ptr [ypos], ax
  mov al, 15
  test bl, 1
  jz no_left
  mov al, 12
no_left:
  test bl, 2
  jz no_right
  mov al, 10
no_right:
  mov byte ptr [color], al
  jmp loop_mouse
wait_in:
  in al, 0x64
  test al, 2
  jnz wait_in
  ret
read_byte:
  in al, 0x64
  test al, 1
  jz read_byte
  in al, 0x60
  ret
draw:
  mov ax, word ptr [ypos]
  mov cx, 320
  mul cx
  add ax, word ptr [xpos]
  mov di, ax
  mov al, byte ptr [color]
  mov dx, 5
stamp:
  mov cx, 5
  rep stosb
  add di, 315
  dec dx
  jnz stamp
  ret
xpos: .word 0
ypos: .word 0
color: .byte 15
.org 510
.word 0xaa55
