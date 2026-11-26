; program uses a pointer register to track 5 entered characters
; the storage works similar to an array 

.ORIG x3000
    LEA R0, inputs; print out inputs
    PUTS
    LEA R2, STORAGE; load address of storage into reg 2
    AND R3, R3, #0; set R3 to zero
    ADD R3, R3, #5; set our counter to 5

START 
    LDI R1, KBSR; load keyboard status reg into R1
    BRzp START; loop if no character

    LDI R0, KBDR; load keyboard reg into R0
    STR R0, R2, #0; store into storage(memory)
    ADD R2, R2, #1; moves to next memory location
    ADD R3, R3, #-1; decrease counter

    BRp START; loop until counter is not positive (0)

    ; output
    LEA R2, STORAGE; load address of storage
    AND R3, R3, #0; clear R3
    ADD R3, R3, #5; set counter to 5

OUTPUT
    LDR R0, R2, #0; load R0 with R2
    OUT; displays R0

    ADD R2, R2, #1; next memory
    ADD R3, R3, #-1; decrease counter

    BRp OUTPUT; loop until 0
    
    LEA R0, newline; add newline
    PUTS

    HALT; end of program

; data declarations
KBSR .FILL xFE00; keyboard status reg
KBDR .FILL xFE02; keyboard data reg

inputs .STRINGZ "Enter five inputs\n"
newline .STRINGZ "\n"

STORAGE .BLKW 5

.END

    