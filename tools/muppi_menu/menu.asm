; SPDX-License-Identifier: MIT
; Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
; Muppi menu, bank 0. Assembled by sm83asm.py (build_menu.py puts the layout constants above).

; ---- hardware
rP1 = $00
rSCX = $43
rLCDC = $40
rSTAT = $41
rLY = $44
rLYC = $45
rDMA = $46
rBGP = $47
rOBP0 = $48
rOBP1 = $49
rVBK = $4F
rBCPS = $68
rBCPD = $69
rOCPS = $6A
rOCPD = $6B
rIF = $0F
rIE = $FF
rNR52 = $26

; ---- memory
wCount = $C000
wSel = $C001
wOld = $C002
wPrev = $C003
wRepeat = $C004
wFrame = $C005
wTmp = $C006
wStride = $C009         ; rows between games: 2 when 4 or fewer, else 1
wDirty = $C008          ; bit 0 rows+info+cursor, bit 1 boxes, bit 2 dots (one per vblank)
wSlot = $C010
wFirst = $C018
wNblk = $C020
wBoff = $C028
wBsize = $C030
wBlkUsed = $C040        ; 8 bytes, 1 = some game (or the menu) uses this block
wDotUsed = $C048        ; 16 bytes, 1 = some game uses this 8 KiB of save
wOAM = $C100
hDMA = $FF80
hIsCGB = $FFA0
hVbl = $FFA1
hScroll = $FFA2
hStub = $FFB0

MAP = $9800

org $0040
    jp vblank
org $0048
    jp stat

org $0100
    nop
    jp start

org $0150
start:
    di
    ld sp,$DFFF
    ld c,0
    cp $11                  ; A = $11 after the CGB boot ROM
    jr nz,.dmg
    inc c
.dmg:
    ld a,c
    ldh [hIsCGB],a
.wv:
    ldh a,[rLY]
    cp 144
    jr c,.wv
    xor a
    ldh [rLCDC],a
    ldh [rIF],a
    ld a,$80
    ldh [rNR52],a           ; sound on (music later)

    ; tiles
    ld hl,$9000
    ld de,bgtiles
    ld bc,2048
    call copy
    ld hl,$8800
    ld de,bgtiles+2048
    ld bc,2048
    call copy
    ld hl,$8000
    ld de,objtiles
    ld bc,OBJ_N*16
    call copy
    ; map
    ld hl,MAP
    ld de,bgmap
    ld bc,18*32
    call copy
    ld hl,MAP+TICK_ROW*32
    ld de,tick
    ld bc,32
    call copy

    ldh a,[hIsCGB]
    or a
    jr z,.nocgb
    ld a,1
    ldh [rVBK],a
    ld hl,MAP
    ld de,bgattr
    ld bc,18*32
    call copy
    xor a
    ldh [rVBK],a
    ld a,$80
    ldh [rBCPS],a
    ld hl,bgpal
    ld b,64
.bp:
    ld a,[hl+]
    ldh [rBCPD],a
    dec b
    jr nz,.bp
    ld a,$80
    ldh [rOCPS],a
    ld hl,objpal
    ld b,32
.op:
    ld a,[hl+]
    ldh [rOCPD],a
    dec b
    jr nz,.op
.nocgb:
    ld a,$E4
    ldh [rBGP],a
    ld a,$D0
    ldh [rOBP0],a
    ld a,$E0
    ldh [rOBP1],a

    ; OAM shadow and the DMA routine
    ld hl,wOAM
    ld b,160
    xor a
.co:
    ld [hl+],a
    dec b
    jr nz,.co
    ld hl,hDMA
    ld de,dmacode
    ld bc,dmaend-dmacode
    call copy
    ld hl,wOAM
    ld de,oaminit
    ld bc,oamend-oaminit
    call copy
    ldh a,[hIsCGB]
    or a
    jr nz,.oamc
    ld hl,wOAM+3            ; DMG: palette bit 4 instead of the CGB palette number
    ld b,40
.od:
    ld a,[hl]
    and 7
    ld a,0
    jr z,.od0
    ld a,$10
.od0:
    ld [hl+],a
    inc hl
    inc hl
    inc hl
    dec b
    jr nz,.od
.oamc:

    ; clear variables
    ld hl,$C000
    ld b,$80
    xor a
.cv:
    ld [hl+],a
    dec b
    jr nz,.cv
    ld a,1
    ld [wBlkUsed],a         ; block 0 is the menu

    call readlist
    ld a,[wCount]
    cp 5
    ld a,2
    jr c,.st
    dec a
.st:
    ld [wStride],a
    call drawlist
    call music_init
    xor a
    ld [wSel],a
    ld [wOld],a
    ld a,[wCount]
    or a
    call nz,drawall

    ld a,TICK_ROW*8
    ldh [rLYC],a
    ld a,$40
    ldh [rSTAT],a
    ld a,$03
    ldh [rIE],a
    xor a
    ldh [rIF],a
    ldh [hScroll],a
    ld a,$83
    ldh [rLCDC],a
    ei

main:
    halt
    nop
    ldh a,[hVbl]
    or a
    jr z,main
    xor a
    ldh [hVbl],a
    call stage              ; VRAM work first, while the vblank lasts
    call music_tick
    call joypad             ; b = pressed now (with repeat for up/down)
    ld a,[wCount]
    or a
    jr z,.tick
    bit 6,b
    jr z,.nup
    ld a,[wSel]
    or a
    jr z,.nup
    ld [wOld],a
    dec a
    ld [wSel],a
    ld a,7
    ld [wDirty],a
    jr .tick
.nup:
    bit 7,b
    jr z,.ndn
    ld a,[wCount]
    dec a
    ld c,a
    ld a,[wSel]
    cp c
    jr nc,.ndn
    ld [wOld],a
    inc a
    ld [wSel],a
    ld a,7
    ld [wDirty],a
    jr .tick
.ndn:
    ld a,b
    and $09                 ; A or START
    jr z,.tick
    jp launch
.tick:
    ld a,[wFrame]
    inc a
    ld [wFrame],a
    and 1
    jr nz,main
    ldh a,[hScroll]
    inc a
    ldh [hScroll],a
    jr main

; ---- interrupts
vblank:
    push af
    call hDMA
    xor a
    ldh [rSCX],a
    inc a
    ldh [hVbl],a
    pop af
    reti
stat:
    push af
    ldh a,[hScroll]
    ldh [rSCX],a
    pop af
    reti

; ---- joypad: b = newly pressed (A B Sel Start R L U D = bits 0..7); up/down repeat
joypad:
    ld a,$20
    ldh [rP1],a
    ldh a,[rP1]
    ldh a,[rP1]
    cpl
    and $0F
    swap a
    ld b,a
    ld a,$10
    ldh [rP1],a
    ldh a,[rP1]
    ldh a,[rP1]
    ldh a,[rP1]
    ldh a,[rP1]
    cpl
    and $0F
    or b
    ld c,a                  ; c = held
    ld a,$30
    ldh [rP1],a
    ld a,[wPrev]
    cpl
    and c
    ld b,a                  ; b = new
    ld a,c
    ld [wPrev],a
    and $C0
    jr z,.norep
    ld a,[wRepeat]
    inc a
    cp 24
    jr c,.rs
    ld a,c
    and $C0
    or b
    ld b,a
    ld a,18
.rs:
    ld [wRepeat],a
    ret
.norep:
    xor a
    ld [wRepeat],a
    ret

; ---- read the name list (bank 7 = flash $1C000) into the tables and VRAM (LCD off)
readlist:
    ld a,7
    ld [$2000],a
    ld c,1                  ; slot
.slot:
    ; hl = $4000 + c * $200
    ld a,c
    add a,a
    add a,$40
    ld h,a
    ld l,0
    ld a,[hl]
    cp c
    jp nz,.next
    inc hl
    inc hl
    inc hl
    ld a,[hl]               ; block count
    dec hl
    dec hl
    or a
    jp z,.next
    cp 8
    jp nc,.next
    ; e = index in the tables
    ld a,[wCount]
    ld e,a
    ld d,0
    push hl
    ld hl,wSlot
    add hl,de
    ld [hl],c
    pop hl
    ld a,[hl+]              ; [1] first block
    push hl
    ld hl,wFirst
    add hl,de
    ld [hl],a
    pop hl
    ld a,[hl+]              ; [2] save offset (8 KiB)
    push hl
    ld hl,wBoff
    add hl,de
    ld [hl],a
    pop hl
    ld a,[hl+]              ; [3] blocks (low byte of a 16-bit count)
    push hl
    ld hl,wNblk
    add hl,de
    ld [hl],a
    pop hl
    inc hl
    ld a,[hl]               ; [5] save size (8 KiB, low byte of a 16-bit count)
    cp 17
    jr c,.bs
    ld a,16
.bs:
    push hl
    ld hl,wBsize
    add hl,de
    ld [hl],a
    pop hl
    ; mark blocks and save units as used
    push bc
    push hl
    ld hl,wFirst
    add hl,de
    ld a,[hl]
    ld b,a
    ld hl,wNblk
    add hl,de
    ld a,[hl]
    ld c,a
.mb:
    ld a,b
    cp 8
    jr nc,.mbx
    push hl
    ld hl,wBlkUsed
    add a,l
    ld l,a
    ld [hl],1
    pop hl
    inc b
    dec c
    jr nz,.mb
.mbx:
    ld hl,wBoff
    add hl,de
    ld a,[hl]
    ld b,a
    ld hl,wBsize
    add hl,de
    ld a,[hl]
    or a
    jr z,.msx
    ld c,a
.ms:
    ld a,b
    cp 16
    jr nc,.msx
    push hl
    ld hl,wDotUsed
    add a,l
    ld l,a
    ld [hl],1
    pop hl
    inc b
    dec c
    jr nz,.ms
.msx:
    pop hl
    pop bc
    ; title picture: record + $3F, TITLE_TILES tiles -> $8800 + e * TITLE_TILES * 16
    push bc
    ld a,l
    and $00
    add a,$3F
    ld l,a                  ; hl = record + $3F (record is $200-aligned)
    push hl
    ld hl,$8800
    ld a,e
    or a
    jr z,.t0
    ld bc,TITLE_TILES*16
.tm:
    add hl,bc
    dec a
    jr nz,.tm
.t0:
    ld d,h
    ld e,l
    pop hl
    ld b,TITLE_TILES*16
.tc:
    ld a,[hl+]
    ld [de],a
    inc de
    dec b
    jr nz,.tc
    pop bc
    ld a,[wCount]
    inc a
    ld [wCount],a
.next:
    inc c
    ld a,c
    cp 8
    jp c,.slot
    ld a,1
    ld [$2000],a
    ret

; ---- list rows: titles and the info labels (LCD off)
drawlist:
    ld a,[wCount]
    or a
    jr nz,.have
    ld hl,MAP+LIST_ROW0*32+2
    ld de,empty
    ld bc,EMPTY_N
    jp copy
.have:
    ld c,0                  ; k
.row:
    call rowaddr            ; hl = MAP + (LIST_ROW0+k)*32
    push hl
    ld de,BADGE_COL
    add hl,de
    ld a,c
    add a,badge&255
    ld e,a
    ld a,0
    adc a,badge>>8
    ld d,a
    ld a,[de]
    ld [hl],a
    pop hl
    ld de,TITLE_COL
    add hl,de
    ; first tile id = TITLE0 + k*TITLE_TILES
    ld a,c
    ld b,a
    xor a
.mul:
    inc b
    dec b
    jr z,.md
    add a,TITLE_TILES
    dec b
    jr .mul
.md:
    add a,TITLE0
    ld b,TITLE_TILES
.tl:
    ld [hl+],a
    inc a
    dec b
    jr nz,.tl
    inc c
    ld a,[wCount]
    cp c
    jr nz,.row
    ; labels of the info line
    ld hl,MAP+INFO_ROW*32+INFO_LB
    ld de,lab_b
    ld bc,LAB_B_N
    call copy
    ld hl,MAP+INFO_ROW*32+INFO_LS
    ld de,lab_s
    ld bc,LAB_S_N
    jp copy

; hl = MAP + (LIST_ROW0 + c) * 32
rowaddr:
    call rowof
    add a,LIST_ROW0
    ld l,a
    ld h,0
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    add hl,hl
    ld de,MAP
    add hl,de
    ret

; a = c * stride
rowof:
    ld a,[wStride]
    dec a
    ld a,c
    ret z
    add a,a
    ret

; ---- selection: rows old/new, info line, boxes, dots, cursor
drawsel:
    ld a,[wCount]
    or a
    ret z
    ld a,[wOld]
    ld c,a
    call drawrow
    ld a,[wSel]
    ld c,a
    call drawrow
    ; info: blocks
    ld a,[wSel]
    ld e,a
    ld d,0
    ld hl,wFirst
    add hl,de
    ld b,[hl]               ; first
    ld hl,wNblk
    add hl,de
    ld c,[hl]               ; count
    ld hl,MAP+INFO_ROW*32+INFO_B0
    ld a,b
    add a,digits&255
    push hl
    ld l,a
    ld h,digits>>8
    ld a,[hl]
    pop hl
    ld [hl+],a
    ld a,c
    cp 1
    jr nz,.range
    ld a,T_BLANK
    ld [hl+],a
    ld [hl+],a
    jr .save
.range:
    ld a,T_DASH
    ld [hl+],a
    ld a,b
    add a,c
    dec a
    push hl
    add a,digits&255
    ld l,a
    ld h,digits>>8
    ld a,[hl]
    pop hl
    ld [hl+],a
.save:
    ld hl,wBsize
    add hl,de
    ld a,[hl]               ; 0..16
    ld c,a
    add a,a
    add a,a
    add a,c                 ; * 5
    ld e,a
    ld d,0
    ld hl,savetxt
    add hl,de
    ld d,h
    ld e,l
    ld hl,MAP+INFO_ROW*32+INFO_S0
    ld bc,5
    call copy
    ; cursor sprite (OAM 4): y = (LIST_ROW0+sel)*8+16, x = 18*8+8
    ld a,[wSel]
    ld c,a
    call rowof
    add a,LIST_ROW0
    add a,a
    add a,a
    add a,a
    add a,16
    ld [wOAM+4*4],a
    ret

drawall:
    call drawsel
    call drawboxes
    jp drawdots

stage:
    ld a,[wDirty]
    or a
    ret z
    ld a,[wCount]
    or a
    jr nz,.go
    xor a
    ld [wDirty],a
    ret
.go:
    ld a,[wDirty]
    bit 0,a
    jr z,.s1
    res 0,a
    ld [wDirty],a
    jp drawsel
.s1:
    bit 1,a
    jr z,.s2
    res 1,a
    ld [wDirty],a
    jp drawboxes
.s2:
    res 2,a
    ld [wDirty],a
    jp drawdots

; draw row c: badge tile; on CGB the row's palette
drawrow:
    ld a,[wCount]
    cp c
    ret z
    ret c
    push bc
    call rowaddr
    ld de,BADGE_COL
    add hl,de
    ld a,[wSel]
    cp c
    ld de,badge
    jr nz,.nb
    ld de,badge_sel
.nb:
    ld a,e
    add a,c
    ld e,a
    ld a,d
    adc a,0
    ld d,a
    ld a,[de]
    ld [hl],a
    ldh a,[hIsCGB]
    or a
    jr z,.done
    pop bc
    push bc
    call rowaddr
    inc hl                  ; col 1
    ld a,1
    ldh [rVBK],a
    ld a,[wSel]
    cp c
    ld b,PAL_PANEL
    ld c,PAL_PANEL
    jr nz,.np
    ld b,PAL_HL
    ld c,PAL_RED
.np:
    ld a,b
    ld [hl+],a              ; col 1
    ld a,c
    ld [hl+],a              ; col 2 badge
    ld a,b
    ld e,16                 ; cols 3..18
.pa:
    ld [hl+],a
    dec e
    jr nz,.pa
    xor a
    ldh [rVBK],a
.done:
    pop bc
    ret

; boxes: block 0..7 at BOX_ROW, 2 tiles each from BOX_COL
drawboxes:
    ld a,[wSel]
    ld e,a
    ld d,0
    ld hl,wFirst
    add hl,de
    ld a,[hl]
    ld [wTmp],a             ; first
    ld hl,wNblk
    add hl,de
    ld a,[hl]
    ld hl,wTmp
    add a,[hl]
    ld [wTmp+1],a           ; end (exclusive)
    ld c,0                  ; block
    ld hl,MAP+BOX_ROW*32+BOX_COL
.b:
    ; state in d: 0 free 1 used 2 sel
    ld d,0
    push hl
    ld a,c
    ld hl,wBlkUsed
    add a,l
    ld l,a
    ld a,[hl]
    or a
    jr z,.nu
    ld d,1
.nu:
    ld a,[wTmp]
    ld b,a
    ld a,c
    cp b
    jr c,.ns
    ld a,[wTmp+1]
    ld b,a
    ld a,c
    cp b
    jr nc,.ns
    ld d,2
.ns:
    pop hl
    ld a,d
    or a
    ld a,T_BOXF_L
    ld e,PAL_BG
    jr z,.put
    dec d
    ld a,T_BOXU_L
    ld e,PAL_USED
    jr z,.put
    ld a,T_BOXS_L
    ld e,PAL_SEL
.put:
    ld [hl+],a
    inc a
    ld [hl-],a
    ldh a,[hIsCGB]
    or a
    jr z,.np
    ld a,1
    ldh [rVBK],a
    ld a,e
    ld [hl+],a
    ld [hl-],a
    xor a
    ldh [rVBK],a
.np:
    inc hl
    inc hl
    inc c
    ld a,c
    cp 8
    jr nz,.b
    ret

; save dots: 16 units at SAVE_ROW from SAVE_COL
drawdots:
    ld a,[wSel]
    ld e,a
    ld d,0
    ld hl,wBoff
    add hl,de
    ld a,[hl]
    ld [wTmp],a
    ld hl,wBsize
    add hl,de
    ld a,[hl]
    ld hl,wTmp
    add a,[hl]
    ld [wTmp+1],a
    ld c,0
    ld hl,MAP+SAVE_ROW*32+SAVE_COL
.d:
    ld d,0
    push hl
    ld a,c
    ld hl,wDotUsed
    add a,l
    ld l,a
    ld a,[hl]
    or a
    jr z,.nu
    ld d,1
.nu:
    ld a,[wTmp]
    ld b,a
    ld a,c
    cp b
    jr c,.ns
    ld a,[wTmp+1]
    ld b,a
    ld a,c
    cp b
    jr nc,.ns
    ld d,2
.ns:
    pop hl
    ld a,d
    or a
    ld a,T_DOTF
    ld e,PAL_BG
    jr z,.put
    dec d
    ld a,T_DOTU
    ld e,PAL_USED
    jr z,.put
    ld a,T_DOTS
    ld e,PAL_SEL
.put:
    ld [hl],a
    ldh a,[hIsCGB]
    or a
    jr z,.np
    ld a,1
    ldh [rVBK],a
    ld [hl],e
    xor a
    ldh [rVBK],a
.np:
    inc hl
    inc c
    ld a,c
    cp 16
    jr nz,.d
    ret

; ---- start the chosen game: copy the switch routine to HRAM and run it there
launch:
    ld hl,wOAM
    ld b,160
    xor a
.clr:
    ld [hl+],a
    dec b
    jr nz,.clr
    halt                    ; the next vblank copies the empty OAM
    nop
    di
    ld a,[wSel]
    ld e,a
    ld d,0
    ld hl,wSlot
    add hl,de
    ld a,[hl]
    or $80
    ld c,a
    xor a
    ldh [rNR52],a
    ld hl,hStub
    ld de,stub
    ld b,stubend-stub
.cs:
    ld a,[de]
    ld [hl+],a
    inc de
    dec b
    jr nz,.cs
    jp hStub

stub:
    ld hl,$0120
    ld [hl],$09
    inc l
    ld [hl],$AA
    inc l
    ld [hl],$55
    ld l,$3F
    ld [hl],$A5
    ld l,$20
    ld [hl],c
    ld l,$3F
    ld [hl],$A5
.stay:
    jr .stay
stubend:

dmacode:
    ld a,wOAM>>8
    ldh [rDMA],a
    ld a,40
.w:
    dec a
    jr nz,.w
    ret
dmaend:

; ---- music: three streams (pulse 1, pulse 2, wave); events (frames, lo, hi), hi $FF = rest, frames 0 = loop
wMus = $C060                ; per channel: ptr(2) start(2) timer(1), 8 bytes apart

music_init:
    ld a,$80
    ldh [rNR52],a
    ld a,$77
    ldh [$24],a             ; NR50
    ld a,$FF
    ldh [$25],a             ; NR51
    ld a,$80
    ldh [$11],a             ; NR11 duty 50%
    ld a,$40
    ldh [$16],a             ; NR21 duty 25%
    xor a
    ldh [$1A],a             ; NR30 off while loading the wave
    ld hl,$FF30
    ld de,wavetab
    ld b,16
.w:
    ld a,[de]
    ld [hl+],a
    inc de
    dec b
    jr nz,.w
    ld de,song_dmg
    ldh a,[hIsCGB]
    or a
    jr z,.s
    ld de,song_cgb
.s:
    ld hl,wMus
    ld b,3
.c:
    ld a,[de]
    ld [hl+],a              ; ptr lo
    ld c,a
    inc de
    ld a,[de]
    ld [hl+],a              ; ptr hi
    inc de
    push af
    ld a,c
    ld [hl+],a              ; start lo
    pop af
    ld [hl+],a              ; start hi
    ld a,1
    ld [hl+],a              ; timer
    inc hl
    inc hl
    inc hl
    dec b
    jr nz,.c
    ret

music_tick:
    ld hl,wMus
    ld c,0
.ch:
    push hl
    push bc
    call chan
    pop bc
    pop hl
    ld de,8
    add hl,de
    inc c
    ld a,c
    cp 3
    jr nz,.ch
    ret

; hl = channel state, c = channel
chan:
    push hl
    ld de,4
    add hl,de
    dec [hl]
    pop hl
    ret nz
.ev:
    ld a,[hl+]
    ld e,a
    ld a,[hl-]
    ld d,a                  ; de = ptr
    ld a,[de]
    or a
    jr nz,.ok
    inc hl                  ; loop: ptr = start
    inc hl
    ld a,[hl+]
    ld e,a
    ld a,[hl-]
    ld d,a
    dec hl
    dec hl
    ld a,e
    ld [hl+],a
    ld a,d
    ld [hl-],a
    ld a,[de]
.ok:
    push hl
    ld b,a                  ; frames
    inc de
    ld a,[de]
    ld [wTmp],a             ; lo
    inc de
    ld a,[de]
    ld [wTmp+1],a           ; hi
    inc de
    ld a,e
    ld [hl+],a
    ld a,d
    ld [hl+],a
    inc hl
    inc hl
    ld [hl],b               ; timer
    pop hl
    ld a,[wTmp+1]
    cp $FF
    jr z,.rest
    ld a,c
    or a
    jr nz,.n2
    ld a,$A4
    ldh [$12],a
    ld a,[wTmp]
    ldh [$13],a
    ld a,[wTmp+1]
    or $80
    ldh [$14],a
    ret
.n2:
    dec a
    jr nz,.n3
    ld a,$72
    ldh [$17],a
    ld a,[wTmp]
    ldh [$18],a
    ld a,[wTmp+1]
    or $80
    ldh [$19],a
    ret
.n3:
    ld a,$80
    ldh [$1A],a
    ld a,$40
    ldh [$1C],a             ; NR32 50%
    ld a,[wTmp]
    ldh [$1D],a
    ld a,[wTmp+1]
    or $80
    ldh [$1E],a
    ret
.rest:
    ld a,c
    or a
    jr nz,.r2
    xor a
    ldh [$12],a
    ret
.r2:
    dec a
    jr nz,.r3
    xor a
    ldh [$17],a
    ret
.r3:
    xor a
    ldh [$1A],a
    ret

wavetab:
    db $01,$23,$45,$67,$89,$AB,$CD,$EF,$FE,$DC,$BA,$98,$76,$54,$32,$10
song_dmg:
    dw canon1, canon2, canon3
song_cgb:
    dw jesu1, jesu2, jesu3
canon1:
    incbin canon1
canon2:
    incbin canon2
canon3:
    incbin canon3
jesu1:
    incbin jesu1
jesu2:
    incbin jesu2
jesu3:
    incbin jesu3

; ---- copy bc bytes from de to hl
copy:
    ld a,b
    or c
    ret z
.c:
    ld a,[de]
    ld [hl+],a
    inc de
    dec bc
    ld a,b
    or c
    jr nz,.c
    ret

; OAM: y, x, tile, attr (attr low 3 bits = CGB palette; DMG gets bit 4 from it)
oaminit:
    db 16+1, 8+4, 0, 0          ; Muppi
    db 16+1, 8+12, 1, 0
    db 16+9, 8+4, 2, 1
    db 16+9, 8+12, 3, 1
    db 0, 8+18*8, 4, 2          ; cursor (y set by drawsel)
    LABEL_OAM
oamend:

align 256
digits:
    incbin digits
badge:
    incbin badge
badge_sel:
    incbin badge_sel
lab_b:
    incbin lab_b
lab_s:
    incbin lab_s
savetxt:
    incbin savetxt
empty:
    incbin empty
tick:
    incbin tick
bgpal:
    incbin bgpal
objpal:
    incbin objpal
bgmap:
    incbin bgmap
bgattr:
    incbin bgattr
objtiles:
    incbin objtiles
bgtiles:
    incbin bgtiles
