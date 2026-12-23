; ------------------------------------------------------------------
; k2drv -- 65816 driver for C programs built with oscar64 (F256K2, Core2x).
;
; Assembled on its own, embedded at $2000, called through the jump table
; below. The compiler never sees 65816 code.
;
; Contract for every entry:
;   - called with jsr, native mode, A/X/Y 8-bit, D = 0, DBR = 0
;     (only `boot` and `init_native` may be entered in emulation mode)
;   - returns the same way; A/X/Y are clobbered
;   - arguments and results go through ARG ($E0-$E7)
;
; The jump table order is an ABI shared with include/k2.c. Append only.
; ------------------------------------------------------------------
        .cpu "65816"
        .autsiz

ARG     = $e0
C_START = $4000                 ; oscar64 startup region, see include/k2.h

MMU_MEM_CTRL     = $0000
MMU_IO_CTRL      = $0001
MMU_EDIT_SLOT_HI = $0003
MMU_EDIT_SLOT7   = $000f
SLOT7_SHADOW     = $010000      ; 8 KB, scratch during init_flat only

INT_PENDING0 = $f01660
INT_MASK0    = $f0166c
SOF_BIT      = $01

MSTR_CTRL_0 = $f01000
MSTR_CTRL_1 = $f01001
BRDR_CTRL   = $f01004
MT_CTRL     = $f01300
MT_CURSOR   = $f01301
MT_TEXT     = $f01304
MT_COLOR    = $f01308
FG_LUT0     = $f08000
BG_LUT0     = $f08800
FONT_ADDR   = $f0a000

COLS       = 80
ROWS       = 60
ROW_BYTES  = COLS * 2
SCR_BYTES  = ROW_BYTES * ROWS
TEXT_ADDR  = $100000            ; both planes in one bank: mvn needs that
COLOR_ADDR = $105000

all8    .macro
        sep #$30
        .as
        .xs
        .endm
all16   .macro
        rep #$30
        .al
        .xl
        .endm

        * = $2000
        jmp boot                ; $2000  PGZ entry
        jmp init_native         ; $2003
        jmp init_flat           ; $2006
        jmp init_text           ; $2009
        jmp far_read            ; $200c
        jmp far_write           ; $200f
        jmp far_fill            ; $2012
        jmp far_peek            ; $2015
        jmp far_poke            ; $2018
        jmp put_char            ; $201b
        jmp put_string          ; $201e
        jmp goto_xy             ; $2021
        jmp set_color           ; $2024
        jmp clear               ; $2027
        jmp get_frames          ; $202a
        jmp wait_frame          ; $202d
        jmp halt                ; $2030

; ------------------------------------------------------------------
; Known state whatever launched us, then the C startup in emulation mode.
; ------------------------------------------------------------------
boot
        sei
        cld
        clc
        xce
        #all16
        lda #0
        tcd
        phk
        plb
        sec
        xce                     ; emulation: forces 8-bit and S = $01xx
        .as
        .xs
        ldx #$ff
        txs
        jsr C_START
halt
        bra halt                ; not wai: interrupts may never be on

; ------------------------------------------------------------------
; Emulation -> native, 8-bit registers, and move the stack from page 1 to
; page $1F so it can grow to several KB. Only return addresses are on it, so
; the live part can simply be copied. Harmless if already native.
; ------------------------------------------------------------------
init_native
        clc
        xce
        bcc _done               ; carry = old E: was already native
        #all16
        tsc                     ; $01xx
        ora #$1f00              ; $1fxx
        tay
        ldx #$fe
_copy   lda $0100,x
        sta $1f00,x
        dex
        dex
        bpl _copy
        tyx
        txs
_done   #all8
        rts

; ------------------------------------------------------------------
; Flat SRAM, flat I/O, RAM-backed vectors, start-of-frame interrupt on.
; Order is load-bearing; it is Core2Test's irq.init_mem / irq.install.
; ------------------------------------------------------------------
init_flat
        jsr init_native
        lda flat_on
        beq _go
        rts
_go     sei
        lda MMU_MEM_CTRL
        ora #$08                ; SRAM_EN
        sta MMU_MEM_CTRL

        rep #$10
        .xl
        ldx #0
_out    lda $e000,x
        sta SLOT7_SHADOW,x
        inx
        cpx #$2000
        bne _out

        lda MMU_MEM_CTRL
        ora #$80                ; EDIT_EN
        sta MMU_MEM_CTRL
        lda MMU_EDIT_SLOT_HI
        and #$3f
        sta MMU_EDIT_SLOT_HI
        lda #$07                ; slot 7 -> SRAM $00E000
        sta MMU_EDIT_SLOT7

        ldx #0
_back   lda SLOT7_SHADOW,x
        sta $e000,x
        inx
        cpx #$2000
        bne _back

        lda MMU_MEM_CTRL
        and #$7f
        sta MMU_MEM_CTRL

        lda MMU_IO_CTRL
        ora #$30                ; MOVE_IO + MOVE_FLASH
        sta MMU_IO_CTRL

        ldx #3                  ; mask and acknowledge everything
        lda #$ff
_mask   sta INT_MASK0,x
        sta INT_PENDING0,x
        dex
        bpl _mask

        #all16
        lda #stray
        sta $ffe4               ; COP
        sta $ffe6               ; BRK
        sta $ffe8               ; ABORT
        sta $ffea               ; NMI
        lda #sof_irq
        sta $ffee               ; IRQ
        #all8

        lda #$ff ^ SOF_BIT
        sta INT_MASK0
        lda #1
        sta flat_on
        cli
        rts

; ------------------------------------------------------------------
; A/X/Y are pushed at the interrupted widths; plp restores those widths
; before the pulls.
; ------------------------------------------------------------------
sof_irq
        pha
        phx
        phy
        php
        phb
        phd
        #all16
        lda #0
        tcd
        #all8
        phk
        plb
        lda INT_PENDING0
        and #SOF_BIT
        beq _no
        sta INT_PENDING0        ; write 1 to clear
        inc frames
        bne _no
        inc frames + 1
_no     pld
        plb
        plp
        ply
        plx
        pla
stray   rti

; ------------------------------------------------------------------
; ARG+0 far address (3), ARG+3 near address (2), ARG+5 length (2)
; ------------------------------------------------------------------
far_read
        #all16
        ldy ARG+5
        tya
        lsr a
        bcc _even
        dey                     ; odd length: top byte on its own
        sep #$20
        lda [ARG],y
        sta (ARG+3),y
        rep #$20
_even   cpy #0
        beq _done
_loop   dey
        dey
        lda [ARG],y
        sta (ARG+3),y
        cpy #0
        bne _loop
_done   #all8
        rts

far_write
        #all16
        ldy ARG+5
        tya
        lsr a
        bcc _even
        dey
        sep #$20
        lda (ARG+3),y
        sta [ARG],y
        rep #$20
_even   cpy #0
        beq _done
_loop   dey
        dey
        lda (ARG+3),y
        sta [ARG],y
        cpy #0
        bne _loop
_done   #all8
        rts

; ARG+0 far address (3), ARG+3 value, ARG+5 length (2)
far_fill
        rep #$10
        .xl
        ldy ARG+5
        beq _done
        lda ARG+3
_loop   dey
        sta [ARG],y
        cpy #0
        bne _loop
_done   #all8
        rts

; Exactly one 8-bit access, so these are safe on I/O registers.
far_peek
        lda [ARG]
        sta ARG+3
        rts
far_poke
        lda ARG+3
        sta [ARG]
        rts

; ------------------------------------------------------------------
; 80 x 60 memory text, 8x8 font. Register writes follow textpic, which is
; proven on hardware.
; ------------------------------------------------------------------
init_text
        jsr init_flat
        lda #0
        sta MT_CTRL
        sta MT_CURSOR
        sta BRDR_CTRL

        rep #$10
        .xl
        ldx #0
_font   lda @l font,x
        sta FONT_ADDR,x
        inx
        cpx #$0800
        bne _font

        ldx #0
_pal    lda @l palette,x
        sta FG_LUT0,x
        sta BG_LUT0,x
        inx
        cpx #palette_end - palette
        bne _pal
        lda #0
_black  sta FG_LUT0,x
        sta BG_LUT0,x
        inx
        cpx #$0400
        bne _black
        #all8

        jsr clear

        lda #<TEXT_ADDR
        sta MT_TEXT
        lda #>TEXT_ADDR
        sta MT_TEXT + 1
        lda #`TEXT_ADDR
        sta MT_TEXT + 2
        lda #<COLOR_ADDR
        sta MT_COLOR
        lda #>COLOR_ADDR
        sta MT_COLOR + 1
        lda #`COLOR_ADDR
        sta MT_COLOR + 2

        lda MSTR_CTRL_1
        and #$fe                ; 60 Hz, 480 lines
        ora #$c0                ; memory text, show its background
        sta MSTR_CTRL_1
        lda #$01                ; text only
        sta MSTR_CTRL_0
        sta MT_CTRL             ; memory text on, 8x8
        rts

; Colour cell: low byte background, high byte foreground.
; ARG+0 foreground, ARG+1 background
set_color
        lda ARG+0
        sta color + 1
        lda ARG+1
        sta color
        rts

; ARG+0 x, ARG+1 y. Out-of-range values are clamped.
goto_xy
        lda ARG+0
        cmp #COLS
        bcc +
        lda #COLS - 1
+       sta pos_x
        lda ARG+1
        cmp #ROWS
        bcc +
        lda #ROWS - 1
+       sta pos_y
        rts

clear
        stz pos_x
        stz pos_y
        #all16
        ldx #SCR_BYTES - 2
_loop   lda #$0020
        sta TEXT_ADDR,x
        lda color
        sta COLOR_ADDR,x
        dex
        dex
        bpl _loop               ; SCR_BYTES is below $8000
        #all8
        rts

; ARG+0 character. 10 or 13 starts a new line, 9 moves to the next multiple
; of 4, as oscar64's own conio does.
put_char
        lda ARG+0
emit
        cmp #10
        beq newline
        cmp #13
        beq newline
        cmp #9
        beq _tab
        sta cell
        #all16
        lda pos_y               ; pos_* are words with a zero high byte
        asl a
        asl a
        adc pos_y               ; y * 5, no carry possible
        asl a
        asl a
        asl a
        asl a                   ; y * 80
        adc pos_x
        asl a
        tax
        lda cell
        sta TEXT_ADDR,x
        lda color
        sta COLOR_ADDR,x
        #all8
        inc pos_x
        lda pos_x
        cmp #COLS
        bcs newline
        rts
_tab    lda #' '
        jsr emit
        lda pos_x
        and #3
        bne _tab
        rts

newline
        stz pos_x
        lda pos_y
        cmp #ROWS - 1
        bcs scroll
        inc pos_y
        rts

scroll
        phb
        #all16
        lda #SCR_BYTES - ROW_BYTES - 1
        ldx #<>TEXT_ADDR + ROW_BYTES
        ldy #<>TEXT_ADDR
        mvn #`TEXT_ADDR, #`TEXT_ADDR
        lda #SCR_BYTES - ROW_BYTES - 1
        ldx #<>COLOR_ADDR + ROW_BYTES
        ldy #<>COLOR_ADDR
        mvn #`COLOR_ADDR, #`COLOR_ADDR
        plb                     ; mvn left DBR at the text bank
        ldx #ROW_BYTES - 2
_blank  lda #$0020
        sta TEXT_ADDR + SCR_BYTES - ROW_BYTES,x
        lda color
        sta COLOR_ADDR + SCR_BYTES - ROW_BYTES,x
        dex
        dex
        bpl _blank
        #all8
        rts

; ARG+0 near address (2) of a NUL-terminated string
put_string
_next   lda (ARG)
        beq _done
        jsr emit
        inc ARG+0
        bne _next
        inc ARG+1
        bne _next
_done   rts

; Result in ARG+0 (2). One 16-bit read, so the interrupt cannot split it.
get_frames
        rep #$20
        .al
        lda frames
        sta ARG+0
        sep #$20
        .as
        rts

; Wait for the next start of frame. Returns at once if interrupts are off.
wait_frame
        lda flat_on
        beq _done
        lda frames
_wait   cmp frames
        beq _wait
_done   rts

; ------------------------------------------------------------------
flat_on .byte 0
frames  .word 0
pos_x   .word 0
pos_y   .word 0
cell    .word 0                 ; character, attribute (always 0)
color   .byte 9, 3              ; background navy, foreground white

; B, G, R, pad
palette
        .byte $00, $00, $00, 0  ; 0 black
        .byte $ff, $ff, $00, 0  ; 1 cyan
        .byte $00, $80, $ff, 0  ; 2 orange
        .byte $ff, $ff, $ff, 0  ; 3 white
        .byte $00, $00, $ff, 0  ; 4 red
        .byte $00, $ff, $00, 0  ; 5 green
        .byte $00, $ff, $ff, 0  ; 6 yellow
        .byte $ff, $00, $00, 0  ; 7 blue
        .byte $80, $80, $80, 0  ; 8 grey
        .byte $30, $18, $08, 0  ; 9 navy
palette_end

font    .binary "f256_bigblue-charset.fnt"

        .cerror * > C_START, "driver overruns the C startup at $4000"
