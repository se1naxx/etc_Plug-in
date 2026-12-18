; SPDX-License-Identifier: MIT
; Copyright (c) 2026 KuroiLoliko (MusashiGBProject)
; Muppi menu, bank 0. Assembled by sm83asm.py (build_menu.py puts the layout constants above).
;
; The game list is a small bitmap (14 x 8 tiles, column by column) so the 7 games sit
; 9 dots apart, with the highlight bar drawn into the bitmap itself. VRAM is written only
; when the PPU lets it (vput waits for mode 0/1 with interrupts off), so drawing can run
; at any time; the music runs in the vblank interrupt and never waits for drawing.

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
wTmp = $C006            ; 2 bytes
wBar = $C008            ; 1 while drawing the selected game
wSrc = $C00A            ; 2 bytes
wMtmp = $C00C           ; 3 bytes, music only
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
; list bitmap: column j (8 tiles) at colbase[j], dot line y at + 2*y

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
    call drawlabels
    ld a,[wCount]
    or a
    jr z,.nog
    ld c,0
.g:
    xor a
    ld [wBar],a
    ld a,c
    or a
    jr nz,.g1
    inc a
    ld [wBar],a             ; game 0 starts selected
.g1:
    push bc
    call drawgame
    pop bc
    inc c
    ld a,[wCount]
    cp c
    jr nz,.g
    call drawinfo
.nog:
    call music_init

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
    ld a,[wFrame]
    inc a
    ld [wFrame],a
    and 1
    jr nz,.nt
    ldh a,[hScroll]
    inc a
    ldh [hScroll],a
.nt:
    call joypad             ; b = pressed now (with repeat for up/down)
    ld a,[wCount]
    or a
    jr z,main
    ld a,[wSel]
    ld d,a
    bit 6,b
    jr z,.nup
    or a
    jr z,.nup
    dec d
.nup:
    bit 7,b
    jr z,.ndn
    ld a,[wCount]
    dec a
    cp d
    jr z,.ndn
    inc d
.ndn:
    ld a,[wSel]
    cp d
    jr z,.nmove
    ld [wOld],a
    ld a,d
    ld [wSel],a
    call drawsel
    jr main
.nmove:
    ld a,b
    and $09                 ; A or START
    jr z,main
    jp launch

; ---- interrupts
vblank:
    push af
    push bc
    push de
    push hl
    call hDMA
    xor a
    ldh [rSCX],a
    inc a
    ldh [hVbl],a
    call music_tick
    pop hl
    pop de
    pop bc
    pop af
    reti
stat:
    push af
    ldh a,[hScroll]
    ldh [rSCX],a
    pop af
    reti

; ---- VRAM writes that wait for the PPU: [hl] = a (vput), attribute bank (vputa)
vput:
    di
    push af
.w:
    ldh a,[rSTAT]
    and 2
    jr nz,.w
    pop af
    ld [hl],a
    ei
    ret
vputa:
    di
    push af
.w:
    ldh a,[rSTAT]
    and 2
    jr nz,.w
    ld a,1
    ldh [rVBK],a
    pop af
    ld [hl],a
    push af
    xor a
    ldh [rVBK],a
    pop af
    ei
    ret
; copy b bytes from de to hl with vput
vcopy:
    ld a,[de]
    call vput
    inc hl
    inc de
    dec b
    jr nz,vcopy
    ret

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

; ---- read the name list (bank 7 = flash $1C000) into the tables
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
    ld a,[hl+]              ; [5..6] save size, in 128-byte units (0, 4=MBC2, 64=8 KiB, 256=32 KiB)
    ld b,a
    ld a,[hl]
    or a
    jr z,.bslo
    ld a,4                  ; 256 units of 128 bytes = 32 KiB = four 8 KiB frames
    jr .bs
.bslo:
    ld a,b
    or a
    jr z,.bs                ; no save
    cp 65
    jr c,.bs1               ; 4 (MBC2) or 64 (8 KiB): one 8 KiB frame
    ld a,16                 ; a size this menu does not know: show it all as used
    jr .bs
.bs1:
    ld a,1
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

; ---- the info labels (or the "no games" line)
drawlabels:
    ld a,[wCount]
    or a
    jr nz,.have
    ld hl,MAP+LIST_MSG_ROW*32+2
    ld de,empty
    ld bc,EMPTY_N
    jp copy
.have:
    ld hl,MAP+INFO_ROW*32+INFO_LB
    ld de,lab_b
    ld bc,LAB_B_N
    call copy
    ld hl,MAP+INFO_ROW*32+INFO_LS
    ld de,lab_s
    ld bc,LAB_S_N
    jp copy

; ---- draw game c into the list bitmap (9 dot lines at y = c*9); wBar = 1 draws the bar
drawgame:
    ld a,7
    ld [$2000],a
    ; source record: $4000 + slot*$200 + $3F
    ld e,c
    ld d,0
    ld hl,wSlot
    add hl,de
    ld a,[hl]
    add a,a
    add a,$40
    ld [wSrc+1],a
    ld a,$3F
    ld [wSrc],a
    ; y*2 = c*18 -> e
    ld a,c
    add a,a
    ld e,a
    add a,a
    add a,a
    add a,a
    add a,e
    ld e,a                  ; e = 2*9*c
    ld b,0                  ; column j
.col:
    ; hl = colbase[j] + e (each column is 8 tiles in a row in VRAM)
    push de
    ld a,b
    add a,a
    add a,colbase&255
    ld l,a
    ld a,0
    adc a,colbase>>8
    ld h,a
    ld a,[hl+]
    ld h,[hl]
    pop de
    add a,e
    ld l,a
    ld a,h
    adc a,0
    ld h,a
    ; de' = source tile for this column
    push bc
    push de
    ld a,b
    or a
    jr nz,.c1
    ; badge digit c+1
    ld a,c
    swap a
    add a,bdig&255
    ld e,a
    ld a,0
    adc a,bdig>>8
    ld d,a
    jr .src
.c1:
    dec a
    swap a                  ; (j-1)*16: title tile j-1 (16 tiles)
    ld e,a
    ld a,[wSrc]
    add a,e
    ld e,a
    ld a,[wSrc+1]
    adc a,0
    ld d,a
.src:
    ; line 0: empty (or bar)
    ld a,[wBar]
    or a
    jr z,.l0
    ld a,$FF
.l0:
    call vput
    inc hl
    xor a
    call vput
    inc hl
    ld b,8
.ln:
    inc de
    ld a,[de]               ; hi
    ld c,a
    dec de
    ld a,[wBar]
    or a
    ld a,[de]               ; lo
    jr z,.nb
    ld a,c
    cpl
    push hl
    ld h,d
    ld l,e
    or [hl]
    pop hl
.nb:
    call vput
    inc hl
    ld a,c
    call vput
    inc hl
    inc de
    inc de
    dec b
    jr nz,.ln
    pop de
    pop bc
    inc b
    ld a,b
    cp LIST_COLS
    jr nz,.col
    ld a,1
    ld [$2000],a
    ret

; ---- selection changed: old row without the bar, new row with it, then the rest
drawsel:
    xor a
    ld [wBar],a
    ld a,[wOld]
    ld c,a
    call drawgame
    ld a,1
    ld [wBar],a
    ld a,[wSel]
    ld c,a
    call drawgame
drawinfo:
    ; cursor sprite (OAM 4): y = 16 + LIST_Y0 + sel*9 + 1
    ld a,[wSel]
    ld c,a
    add a,a
    add a,a
    add a,a
    add a,c
    add a,16+LIST_Y0
    ld [wOAM+4*4],a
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
    call digit
    call vput
    inc hl
    ld a,c
    cp 1
    jr nz,.range
    ld a,T_IBLANK
    call vput
    inc hl
    call vput
    jr .save
.range:
    ld a,T_DASH
    call vput
    inc hl
    ld a,b
    add a,c
    dec a
    call digit
    call vput
.save:
    ld a,[wSel]
    ld e,a
    ld d,0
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
    ld b,5
    call vcopy
    call drawboxes
    jp drawdots

; a = digit tile for 0..9
digit:
    push hl
    add a,digits&255
    ld l,a
    ld h,digits>>8
    ld a,[hl]
    pop hl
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
    call vput
    inc hl
    inc a
    call vput
    ldh a,[hIsCGB]
    or a
    jr z,.np
    ld a,e
    call vputa
    dec hl
    call vputa
    inc hl
.np:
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
    call vput
    ldh a,[hIsCGB]
    or a
    jr z,.np
    ld a,e
    call vputa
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

; ---- music: three streams (pulse 1, pulse 2, wave); events (frames, gate, lo, hi):
; the note sounds `gate` frames and is cut; hi $FF = rest; frames 0 = loop
wMus = $C060                ; per channel: ptr(2) start(2) timer(1) cut(1), 8 bytes apart
wEnv = $C078                ; NR12, NR22, NR32 of the song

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
    xor a
    ld [hl+],a              ; cut
    inc hl
    inc hl
    dec b
    jr nz,.c
    ld hl,wEnv
    ld b,3
.e:
    ld a,[de]
    ld [hl+],a
    inc de
    dec b
    jr nz,.e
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
    ld de,5
    add hl,de
    ld a,[hl]               ; cut
    or a
    jr z,.nc
    dec [hl]
    jr nz,.nc
    call silence
.nc:
    dec hl
    dec [hl]                ; timer
    pop hl
    ret nz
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
    ld a,[de]
.ok:
    push hl
    ld b,a                  ; frames
    inc de
    ld a,[de]
    ld [wMtmp+2],a          ; gate
    inc de
    ld a,[de]
    ld [wMtmp],a            ; lo
    inc de
    ld a,[de]
    ld [wMtmp+1],a          ; hi
    inc de
    ld a,e
    ld [hl+],a
    ld a,d
    ld [hl+],a
    inc hl
    inc hl
    ld [hl],b               ; timer
    inc hl
    ld a,[wMtmp+2]
    ld [hl],a               ; cut
    pop hl
    ld a,[wMtmp+1]
    cp $FF
    jr z,silence
    ld a,c
    or a
    jr nz,.n2
    ld a,[wEnv]
    ldh [$12],a
    ld a,[wMtmp]
    ldh [$13],a
    ld a,[wMtmp+1]
    or $80
    ldh [$14],a
    ret
.n2:
    dec a
    jr nz,.n3
    ld a,[wEnv+1]
    ldh [$17],a
    ld a,[wMtmp]
    ldh [$18],a
    ld a,[wMtmp+1]
    or $80
    ldh [$19],a
    ret
.n3:
    ld a,$80
    ldh [$1A],a
    ld a,[wEnv+2]
    ldh [$1C],a
    ld a,[wMtmp]
    ldh [$1D],a
    ld a,[wMtmp+1]
    or $80
    ldh [$1E],a
    ret

; channel c quiet (DAC off; the next note turns it on again)
silence:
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
    db ENV_CANON
song_cgb:
    dw jesu1, jesu2, jesu3
    db ENV_JESU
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
    db 0, 8+18*8, 4, 2          ; cursor (y set by drawinfo)
    LABEL_OAM
oamend:

align 256
digits:
    incbin digits
savetxt:
    incbin savetxt
bdig:
    incbin bdig
colbase:
    COLBASE
lab_b:
    incbin lab_b
lab_s:
    incbin lab_s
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
