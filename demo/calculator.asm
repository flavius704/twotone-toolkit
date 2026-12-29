; TwoTone Calculator (Sampler) in fasm, for x86-64 and the System V ABI. It does
; exactly what calculator.c and engine.c do:
;
;   calculator-fasm                  opens the window
;   calculator-fasm --test KEYS...   prints the display after these keys, one line
;                                    for each argument, without a window
;
; It never calls the kernel itself, only the C library and TT/AT. All addresses
; are relative, so it can be linked as a position-independent program.

format ELF64

public main

extrn dprintf
extrn puts
extrn strcmp
extrn tt_about
extrn tt_button
extrn tt_display
extrn tt_error_text
extrn tt_grid
extrn tt_init
extrn tt_menu
extrn tt_menu_item
extrn tt_quit
extrn tt_set_application
extrn tt_set_font
extrn tt_set_icon
extrn tt_set_key
extrn tt_set_text
extrn tt_show
extrn tt_span
extrn tt_wait
extrn tt_window

; From twotone.h

TT_API_1         = 1
TT_COLOURS_2     = 2
TT_EVENT_PRESS   = 1
TT_EVENT_CLOSE   = 2
TT_CTRL          = 2
TT_KEY_BACKSPACE = 8
TT_KEY_ENTER     = 13
TT_KEY_ESCAPE    = 27
TT_KEY_DELETE    = 127

EVENT_TYPE = 0          ; places in tt_event
EVENT_ITEM = 8
EVENT_SIZE = 64

; A number is digits / 10^places. digits is below 10^12, places is 0 to 11.
; Zero is never negative.

DIGITS   = 0            ; 8 bytes
PLACES   = 8            ; 4 bytes
NEGATIVE = 12           ; 4 bytes, 0 or 1
NUMBER   = 16           ; the size of it all

LIMIT       = 1000000000000     ; 10^12, the first number with 13 digits
DIGITS_MOST = 12
PLACES_MOST = 11


section '.text' executable align 16

; ---------------------------------------------------------------- the program

main:
        endbr64
        push    rbx
        push    r12
        push    r13             ; now the stack is aligned for calls
        mov     ebx, edi        ; how many arguments
        mov     r12, rsi        ; the arguments
        cmp     ebx, 1
        jle     .window
        mov     rdi, [r12+8]
        lea     rsi, [test_option]
        call    plt strcmp
        test    eax, eax
        jnz     .usage
        add     r12, 16
        sub     ebx, 2

.next_test:
        test    ebx, ebx
        jz      .good
        call    clear
        mov     r13, [r12]
.next_key:
        mov     al, [r13]
        test    al, al
        jz      .print
        inc     r13
        call    press
        jmp     .next_key
.print:
        call    write_number
        lea     rdi, [text]
        call    plt puts
        add     r12, 8
        dec     ebx
        jmp     .next_test

.window:
        mov     edi, TT_API_1
        call    plt tt_init
        mov     ebx, eax
        test    eax, eax
        jnz     .ended
        call    run
        mov     ebx, eax
        call    plt tt_quit
.ended:
        test    ebx, ebx
        jns     .good
        mov     edi, ebx
        call    plt tt_error_text
        mov     edi, 2          ; standard error
        lea     rsi, [error_line]
        mov     rdx, rax
        xor     eax, eax        ; no floating point arguments
        call    plt dprintf
        mov     eax, 1
        jmp     .return

.usage:
        mov     edi, 2
        lea     rsi, [usage_line]
        mov     rdx, [r12]
        xor     eax, eax
        call    plt dprintf
        mov     eax, 2
        jmp     .return

.good:
        xor     eax, eax
.return:
        pop     r13
        pop     r12
        pop     rbx
        ret


; Shows the window until the user closes it. Returns 0 or an error in eax.
run:
        push    rbx             ; only to align the stack
        call    make_window
        mov     eax, [first_error]
        test    eax, eax
        jnz     .return
.wait:
        lea     rdi, [event]
        mov     esi, -1
        call    plt tt_wait
        test    eax, eax
        jle     .return
        mov     eax, [event+EVENT_TYPE]
        cmp     eax, TT_EVENT_CLOSE
        je      .closed
        cmp     eax, TT_EVENT_PRESS
        jne     .wait
        mov     eax, [event+EVENT_ITEM]
        cmp     eax, [quit_item]
        je      .closed
        cmp     eax, [about_item]
        je      .about

        lea     rdx, [items]
        xor     ecx, ecx
.find:
        cmp     eax, [rdx+rcx*4]
        je      .found
        inc     ecx
        cmp     ecx, BUTTONS
        jb      .find
        jmp     .wait
.found:
        imul    ecx, ecx, BUTTON
        lea     rdx, [buttons]
        mov     al, [rdx+rcx+BUTTON_KEY]
        call    press
        call    write_number
        mov     edi, [display_item]
        lea     rsi, [text]
        call    plt tt_set_text
        jmp     .wait

.about:
        mov     edi, [window]
        lea     rsi, [title]
        lea     rdx, [version]
        lea     rcx, [notice]
        call    plt tt_about
        jmp     .wait

.closed:
        xor     eax, eax
.return:
        pop     rbx
        ret


; Looks at a result in eax and remembers the first error. After one, the next
; calls may fail too, because they get no handle, but the first one says why.
; Changes nothing else.
check:
        test    eax, eax
        jns     .return
        cmp     [first_error], 0
        jne     .return
        mov     [first_error], eax
.return:
        ret


make_window:
        push    rbx
        push    rbp
        push    r12
        push    r13
        push    r14

        lea     rdi, [application]
        call    plt tt_set_application
        call    check
        mov     edi, 32
        mov     esi, 32
        mov     edx, 4
        lea     rcx, [icon]
        call    plt tt_set_icon
        call    check
        lea     rdi, [title]
        mov     esi, TT_COLOURS_2
        call    plt tt_window
        call    check
        mov     [window], eax

        mov     edi, eax
        lea     rsi, [file_text]
        call    plt tt_menu
        call    check
        mov     ebx, eax
        mov     edi, [window]
        lea     rsi, [help_text]
        call    plt tt_menu
        call    check
        mov     ebp, eax

        mov     edi, ebx
        lea     rsi, [quit_text]
        call    plt tt_menu_item
        call    check
        mov     [quit_item], eax
        mov     edi, eax
        mov     esi, 'q'
        mov     edx, TT_CTRL
        call    plt tt_set_key
        call    check
        mov     edi, ebp
        lea     rsi, [about_text]
        call    plt tt_menu_item
        call    check
        mov     [about_item], eax

        mov     edi, [window]
        lea     rsi, [zero_text]
        call    plt tt_display
        call    check
        mov     [display_item], eax
        mov     edi, [window]
        mov     esi, 4
        call    plt tt_grid
        call    check
        mov     r14d, eax

        lea     rbx, [buttons]
        xor     ebp, ebp        ; which button
.next_button:
        mov     edi, r14d
        mov     rsi, rbx        ; its text comes first
        call    plt tt_button
        call    check
        lea     rdx, [items]
        mov     [rdx+rbp*4], eax
        mov     r12d, eax
        mov     edi, eax
        lea     rsi, [bundled_font]
        mov     edx, 32
        call    plt tt_set_font
        call    check
        mov     edi, r12d
        movzx   esi, byte [rbx+BUTTON_WIDTH]
        mov     edx, 1
        call    plt tt_span
        call    check
        xor     r13d, r13d
.next_key:
        mov     esi, [rbx+BUTTON_KEYBOARD+r13*4]
        test    esi, esi
        jz      .button_done
        mov     edi, r12d
        xor     edx, edx
        call    plt tt_set_key
        call    check
        inc     r13d
        cmp     r13d, 4
        jb      .next_key
.button_done:
        add     rbx, BUTTON
        inc     ebp
        cmp     ebp, BUTTONS
        jb      .next_button

        mov     edi, [window]
        call    plt tt_show
        call    check
        pop     r14
        pop     r13
        pop     r12
        pop     rbp
        pop     rbx
        ret


; ------------------------------------------------- arithmetic with 128 bits
;
; An exact result is a whole number in rdx:rax, high and low half, together with
; its places in ecx. The largest is below 10^35, and 128 bits hold 3 * 10^38. So
; nothing here can overflow, and there is no floating point.
;
; The functions from here on call no library and leave rbx, rbp and r12 to r15
; alone. Everything else may change.

; rdx:rax = rdx:rax * 10. Uses r8 and r9.
times_ten:
        mov     r8, rdx
        mov     r9d, 10
        mul     r9
        imul    r8, r8, 10
        add     rdx, r8
        ret

; rdx:rax = rdx:rax / 10, and the digit that falls off in r8. Uses r9 and r10.
divide_by_ten:
        mov     r9d, 10
; The same with any number in r9 that is not 0.
divide_by_r9:
        mov     r8, rax
        mov     rax, rdx
        xor     edx, edx
        div     r9
        mov     r10, rax        ; the high half of the result
        mov     rax, r8
        div     r9              ; the rest of the high half is still in rdx
        mov     r8, rdx
        mov     rdx, r10
        ret

; rdx:rax = -rdx:rax
negate:
        neg     rax
        adc     rdx, 0
        neg     rdx
        ret

; rdx:rax = the digits of the number at rdi, as if it had ecx places. It must not
; have more. Uses r8 to r10.
with_places:
        mov     rax, [rdi+DIGITS]
        xor     edx, edx
        mov     r10d, [rdi+PLACES]
.next:
        cmp     r10d, ecx
        jge     .return
        call    times_ten
        inc     r10d
        jmp     .next
.return:
        ret

; total = total OPERATION number. The operation is in al, rdi points to the number.
calculate:
        cmp     al, '*'
        je      .multiply
        cmp     al, '/'
        je      .divide

        mov     r11d, [rdi+NEGATIVE]
        cmp     al, '-'
        jne     .add
        xor     r11d, 1
.add:
        mov     ecx, [rdi+PLACES]
        cmp     ecx, [total+PLACES]
        cmovl   ecx, [total+PLACES]
        call    with_places
        test    r11d, r11d
        jz      .second_ready
        call    negate
.second_ready:
        push    rdx
        push    rax
        lea     rdi, [total]
        call    with_places
        cmp     dword [total+NEGATIVE], 0
        je      .first_ready
        call    negate
.first_ready:
        pop     r8
        pop     r9
        add     rax, r8
        adc     rdx, r9
        xor     esi, esi
        test    rdx, rdx
        jns     set_total
        call    negate
        mov     esi, 1
        jmp     set_total

.multiply:
        mov     rax, [total+DIGITS]
        mul     qword [rdi+DIGITS]
        mov     ecx, [total+PLACES]
        add     ecx, [rdi+PLACES]
        jmp     .sign

; One place more is worked out than can be shown. That one decides about rounding;
; what comes after it cannot matter.
.divide:
        cmp     qword [rdi+DIGITS], 0
        je      too_large
        mov     rax, [total+DIGITS]
        xor     edx, edx
        mov     ecx, PLACES_MOST + 1
        add     ecx, [rdi+PLACES]
        sub     ecx, [total+PLACES]     ; at least 1
.more_digits:
        call    times_ten
        dec     ecx
        jnz     .more_digits
        mov     r9, [rdi+DIGITS]
        call    divide_by_r9
        mov     ecx, PLACES_MOST + 1
.sign:
        mov     esi, [total+NEGATIVE]
        xor     esi, [rdi+NEGATIVE]
        ; goes on in set_total

; total = the exact result rdx:rax with ecx places, negative if esi is 1. It is
; rounded once, half away from zero, to what the display can show.
set_total:
        xor     r11d, r11d      ; the last digit that fell off
.is_it_short:
        cmp     ecx, PLACES_MOST
        jg      .shorten
        test    rdx, rdx
        jnz     .shorten
        mov     r8, LIMIT
        cmp     rax, r8
        jb      .short
.shorten:
        test    ecx, ecx
        jz      too_large
        call    divide_by_ten
        mov     r11d, r8d
        dec     ecx
        jmp     .is_it_short
.short:
        cmp     r11d, 5
        jb      .rounded
        inc     rax
        xor     r11d, r11d
        jmp     .is_it_short    ; 9.99... may have become 10
.rounded:
        call    drop_zeros
        test    rax, rax
        cmovz   esi, eax
        mov     [total+DIGITS], rax
        mov     [total+PLACES], ecx
        mov     [total+NEGATIVE], esi
        ret

too_large:
        mov     [has_error], 1
        ret

; Removes the zeros at the end of the digits in rax with ecx places. Uses rdx, r8
; and r9.
drop_zeros:
        mov     r9d, 10
.next:
        test    ecx, ecx
        jz      .return
        mov     r8, rax
        xor     edx, edx
        div     r9
        test    edx, edx
        jnz     .one_too_many
        dec     ecx
        jmp     .next
.one_too_many:
        mov     rax, r8
.return:
        ret


; ------------------------------------------------------------------ the keys

; Forgets everything.
clear:
        lea     rdi, [state]
        xor     eax, eax
        mov     ecx, STATE
        rep     stosb
        ret

; al is the key: 0 to 9 . + - * / = C, ~ for +/- and < for the arrow. Others do
; nothing.
press:
        cmp     al, 'C'
        je      clear
        cmp     [has_error], 0
        jne     .return
        cmp     al, '.'
        je      type_point
        cmp     al, '<'
        je      take_back
        cmp     al, '~'
        je      change_sign
        cmp     al, '='
        je      equals
        cmp     al, '+'
        je      choose_operation
        cmp     al, '-'
        je      choose_operation
        cmp     al, '*'
        je      choose_operation
        cmp     al, '/'
        je      choose_operation
        cmp     al, '0'
        jb      .return
        cmp     al, '9'
        jbe     type_digit
.return:
        ret

; Begins a new second number, unless one is being typed. Leaves rsi alone.
start_typing:
        mov     eax, [has_operand]
        and     eax, [typing]
        jnz     .return
        mov     qword [operand+DIGITS], 0
        mov     dword [operand+PLACES], 0
        mov     dword [operand+NEGATIVE], 0
        mov     [has_point], 0
        mov     [has_operand], 1
        mov     [typing], 1
.return:
        ret

; eax = how many digits the display needs for the number at rdi, with the 0 before
; the point. Uses rcx, rdx and r9.
length_of:
        mov     rax, [rdi+DIGITS]
        mov     r9d, 10
        xor     ecx, ecx
.next:
        inc     ecx
        xor     edx, edx
        div     r9
        test    rax, rax
        jnz     .next
        mov     eax, [rdi+PLACES]
        inc     eax
        cmp     eax, ecx
        cmovl   eax, ecx
        ret

type_digit:
        movzx   esi, al
        sub     esi, '0'
        call    start_typing
        ; A 0 that stands alone is replaced, so it takes no room.
        cmp     qword [operand+DIGITS], 0
        jne     .is_there_room
        cmp     [has_point], 0
        je      .append
.is_there_room:
        lea     rdi, [operand]
        call    length_of
        cmp     eax, DIGITS_MOST
        jge     .return
.append:
        imul    rax, [operand+DIGITS], 10
        add     rax, rsi
        mov     [operand+DIGITS], rax
        mov     eax, [has_point]
        add     [operand+PLACES], eax
.return:
        ret

type_point:
        call    start_typing
        lea     rdi, [operand]
        call    length_of
        cmp     eax, DIGITS_MOST
        jge     .return
        mov     [has_point], 1
.return:
        ret

take_back:
        mov     eax, [has_operand]
        and     eax, [typing]
        jz      .return                 ; results cannot be taken back
        cmp     [has_point], 0
        je      .digit
        cmp     dword [operand+PLACES], 0
        jne     .digit
        mov     [has_point], 0
        ret
.digit:
        mov     rax, [operand+DIGITS]
        xor     edx, edx
        mov     r9d, 10
        div     r9
        mov     [operand+DIGITS], rax
        mov     ecx, [has_point]
        sub     [operand+PLACES], ecx
        test    rax, rax
        jnz     .return
        mov     dword [operand+NEGATIVE], 0
.return:
        ret

change_sign:
        cmp     [has_operand], 0
        jne     .change
        movdqu  xmm0, xword [total]     ; the number on the display
        movdqu  xword [operand], xmm0
        mov     [has_operand], 1
        mov     [typing], 0
.change:
        cmp     qword [operand+DIGITS], 0
        je      .return
        xor     dword [operand+NEGATIVE], 1
.return:
        ret

; The second number has been typed: it is used now.
finish_operand:
        mov     rax, [operand+DIGITS]
        mov     ecx, [operand+PLACES]
        call    drop_zeros
        mov     [operand+DIGITS], rax
        mov     [operand+PLACES], ecx
        ret

; The operation is in al.
choose_operation:
        push    rax
        cmp     [has_operand], 0
        je      .remember
        call    finish_operand
        mov     al, [operation]
        test    al, al
        jz      .first_number
        lea     rdi, [operand]
        call    calculate
        jmp     .remember
.first_number:
        movdqu  xmm0, xword [operand]
        movdqu  xword [total], xmm0
.remember:
        pop     rax
        mov     [operation], al
        mov     [has_operand], 0
        ret

equals:
        cmp     [has_operand], 0
        je      .zeros_dropped
        call    finish_operand
.zeros_dropped:
        mov     al, [operation]
        test    al, al
        jz      .no_operation
        ; Pressing = again repeats this. "2 + =" uses the 2 twice.
        mov     [last_operation], al
        lea     rsi, [total]
        lea     rdi, [operand]
        cmp     [has_operand], 0
        cmovne  rsi, rdi
        movdqu  xmm0, xword [rsi]
        movdqu  xword [last_operand], xmm0
        jmp     .calculate
.no_operation:
        cmp     [has_operand], 0
        je      .calculate
        movdqu  xmm0, xword [operand]
        movdqu  xword [total], xmm0
.calculate:
        mov     [has_operand], 0
        mov     [operation], 0
        mov     al, [last_operation]
        test    al, al
        jz      .return
        lea     rdi, [last_operand]
        jmp     calculate
.return:
        ret

; Writes what the display shows to `text`, from the last character to the first.
write_number:
        cmp     [has_error], 0
        jne     .error
        lea     rdi, [total]
        mov     r8d, [has_operand]      ; r8d: is there a point?
        test    r8d, r8d
        jz      .chosen
        lea     rdi, [operand]
        and     r8d, [typing]
        and     r8d, [has_point]
.chosen:
        cmp     dword [rdi+PLACES], 0
        je      .point_known
        mov     r8d, 1
.point_known:
        call    length_of
        lea     rsi, [text]
        add     rsi, rax
        add     rsi, r8
        mov     ecx, [rdi+NEGATIVE]
        add     rsi, rcx                ; behind the last character
        mov     byte [rsi], 0
        mov     r10d, eax               ; digits still to write
        mov     r11d, [rdi+PLACES]      ; and how many of them before the point
        mov     rax, [rdi+DIGITS]
        mov     r9d, 10
.next:
        test    r8d, r8d
        jz      .digit
        test    r11d, r11d
        jnz     .digit
        dec     rsi
        mov     byte [rsi], '.'
        xor     r8d, r8d
.digit:
        xor     edx, edx
        div     r9
        add     dl, '0'
        dec     rsi
        mov     [rsi], dl
        dec     r11d
        dec     r10d
        jnz     .next
        test    ecx, ecx
        jz      .return
        mov     byte [rsi-1], '-'
.return:
        ret
.error:
        mov     dword [text], 'Erro'
        mov     word [text+4], 'r'
        ret


section '.rodata' align 8

; The buttons, row by row: the text, what it is for the engine, how many cells
; wide it is, and up to four keys that press it. The first field has room for
; three bytes and the zero.

BUTTON_KEY      = 4
BUTTON_WIDTH    = 5
BUTTON_KEYBOARD = 8
BUTTON          = 24

macro button key, width, first, second, third, [byte]
{
  common
        local start
        start:
        db      byte
        db      start + BUTTON_KEY - $ dup 0
        db      key, width, 0, 0
        dd      first, second, third, 0
}

buttons:
        button  'C', 1, 'c', TT_KEY_ESCAPE, TT_KEY_DELETE, 'C'
        button  '<', 1, TT_KEY_BACKSPACE, 0, 0, 0E2h, 86h, 90h  ; arrow to the left
        button  '~', 1, '~', 'n', 0, '+/-'
        button  '/', 1, '/', ':', 0F7h, 0C3h, 0B7h              ; division sign
        button  '7', 1, '7', 0, 0, '7'
        button  '8', 1, '8', 0, 0, '8'
        button  '9', 1, '9', 0, 0, '9'
        button  '*', 1, '*', 'x', 0D7h, 0C3h, 97h               ; multiplication sign
        button  '4', 1, '4', 0, 0, '4'
        button  '5', 1, '5', 0, 0, '5'
        button  '6', 1, '6', 0, 0, '6'
        button  '-', 1, '-', 0, 0, '-'
        button  '1', 1, '1', 0, 0, '1'
        button  '2', 1, '2', 0, 0, '2'
        button  '3', 1, '3', 0, 0, '3'
        button  '+', 1, '+', 0, 0, '+'
        button  '0', 2, '0', 0, 0, '0'
        button  '.', 1, '.', ',', 0, '.'
        button  '=', 1, '=', TT_KEY_ENTER, 0, '='
BUTTONS = ($ - buttons) / BUTTON

; 32 x 32, made by tools/make-icon.py: the same as in calculator_icon.h.
icon            db 00h, 00h, 00h, 00h, 1Fh, 0FFh, 0FFh, 0F0h
                db 10h, 00h, 00h, 10h, 10h, 00h, 00h, 1Ch
                db 13h, 0FFh, 0FFh, 9Ch, 12h, 00h, 00h, 9Ch
                db 12h, 00h, 4Eh, 9Ch, 12h, 00h, 42h, 9Ch
                db 12h, 00h, 4Eh, 9Ch, 12h, 00h, 48h, 9Ch
                db 12h, 00h, 4Eh, 9Ch, 12h, 00h, 00h, 9Ch
                db 13h, 0FFh, 0FFh, 9Ch, 10h, 00h, 00h, 1Ch
                db 10h, 00h, 00h, 1Ch, 13h, 0DEh, 0F7h, 9Ch
                db 13h, 0DEh, 0F7h, 9Ch, 13h, 0DEh, 0F7h, 9Ch
                db 10h, 00h, 00h, 1Ch, 10h, 00h, 00h, 1Ch
                db 13h, 0DEh, 0F7h, 9Ch, 13h, 0DEh, 0F7h, 9Ch
                db 13h, 0DEh, 0F7h, 9Ch, 10h, 00h, 00h, 1Ch
                db 10h, 00h, 00h, 1Ch, 13h, 0FEh, 0F7h, 9Ch
                db 13h, 0FEh, 0F7h, 9Ch, 13h, 0FEh, 0F7h, 9Ch
                db 10h, 00h, 00h, 1Ch, 1Fh, 0FFh, 0FFh, 0FCh
                db 07h, 0FFh, 0FFh, 0FCh, 07h, 0FFh, 0FFh, 0FCh
application     db 'twotone-calculator-sampler', 0
title           db 'TwoTone Calculator (Sampler)', 0
file_text       db 'File', 0
help_text       db 'Help', 0
quit_text       db 'Quit', 0
about_text      db 'About Calculator', 0
zero_text       db '0'
bundled_font    db 0            ; "", and the end of zero_text
version         db 'Version 0.1', 0
notice          db 'Made with the TwoTone Application Toolkit.', 10
                db 'Copyright (c) 2026 Konstantinas F. Pacevi', 0C4h, 8Dh, 'ius.', 10
                db 'MIT licence.', 10, 10
                db 'Letters from Terminus Font 4.49.1, changed.', 10
                db 'Copyright (C) 2020 Dimitar Toshkov Zhekov.', 10
                db 'SIL Open Font License 1.1.', 0

test_option     db '--test', 0
usage_line      db 'Usage: %s [--test KEYS...]', 10, 0
error_line      db 'Calculator: %s', 10, 0


section '.bss' writeable align 16

; What the calculator knows. All zero means: nothing typed yet.
state:
total:          rb NUMBER       ; the result so far
operand:        rb NUMBER       ; the number being typed
last_operand:   rb NUMBER       ; for pressing = again
has_operand     rd 1            ; 0: the display shows the total
typing          rd 1            ; the operand can still be changed digit by digit
has_point       rd 1            ; a point was typed
has_error       rd 1
operation       rb 1            ; waiting for its second number, or 0
last_operation  rb 1            ; or 0
STATE = $ - state

align 16
event:          rb EVENT_SIZE
text:           rb 16           ; "-0.00000000001" and the zero byte
items           rd BUTTONS      ; the handle of each button
window          rd 1
display_item    rd 1
quit_item       rd 1
about_item      rd 1
first_error     rd 1

section '.note.GNU-stack'
