#include <stdio.h>
#include <stdint.h>
#include <signal.h>
#include <Windows.h>
#include <conio.h>

#define MEMORY_MAX (1 << 16)
uint16_t memory[MEMORY_MAX];

//function definitions
uint16_t sign_extend(uint16_t x, int bit_count);
void update_flags(uint16_t r);
void read_image_file(FILE* file);
uint16_t swap16(uint16_t x);
int read_image(const char* image_path);
uint16_t mem_read(uint16_t address);
void mem_write(uint16_t address, uint16_t val);
void handle_interrupt(int signal);

//input buffering for windows
HANDLE hStdin = INVALID_HANDLE_VALUE;
DWORD fdwMode, fdwOldMode;

void disable_input_buffering()
{
    hStdin = GetStdHandle(STD_INPUT_HANDLE);
    GetConsoleMode(hStdin, &fdwOldMode); /* save old mode */
    fdwMode = fdwOldMode
            ^ ENABLE_ECHO_INPUT  /* no input echo */
            ^ ENABLE_LINE_INPUT; /* return when one or
                                    more characters are available */
    SetConsoleMode(hStdin, fdwMode); /* set new mode */
    FlushConsoleInputBuffer(hStdin); /* clear buffer */
}

void restore_input_buffering()
{
    SetConsoleMode(hStdin, fdwOldMode);
}

uint16_t check_key()
{
    return WaitForSingleObject(hStdin, 1000) == WAIT_OBJECT_0 && _kbhit();
}


//registers
enum
{
    R_R0 = 0,
    R_R1,
    R_R2,
    R_R3,
    R_R4,
    R_R5,
    R_R6,
    R_R7,
    R_PC,   //program counter (tracks cpu location in program)
    R_COND, /*condition code register (tracks sign of last result as P (+), N (-), or Z (zero))
                Only gets set when ADD, AND, NOT, or LD get used    */
    R_COUNT
};

//register storage
uint16_t reg[R_COUNT];

//opcodes
enum
{
    OP_BR = 0,  //branch
    OP_ADD,     //add
    OP_LD,      //load
    OP_ST,         //store
    OP_JSR,     //jump register
    OP_AND,     //bitwise AND
    OP_LDR,     //load register
    OP_STR,     //store register
    OP_RTI,     //unused
    OP_NOT,     //bitwise NOT
    OP_LDI,     //load indirect
    OP_STI,     //store indirect
    OP_JMP,     //jump
    OP_RES,     //reserved
    OP_LEA,     //load effetive adress
    OP_TRAP     //execute trap
};

//condition flags
enum
{
    FL_POS = 1 << 0,    //P
    FL_ZRO = 1 << 1,    //Z
    FL_NEG = 1 << 2     //N
};

//trap codes
enum
{
    TRAP_GETC = 0x20,       //get char from keyboard, not echoed through terminal
    TRAP_OUT = 0x21,        //output a character
    TRAP_PUTS = 0x22,       //output a word string
    TRAP_IN = 0x23,      //get char from keyboard, echoed through terminal
    TRAP_PUTSP = 0x24,      //output a byte string
    TRAP_HALT = 0x25        //halt the program
};

//memory mapped registers
enum
{
    MR_KBSR = 0xFE00,       //keyboard status, indicates whether a key has been pressed
    MR_KBDR = 0xFE02,    //kayboard data, identfies which key was pressed
    MR_DSR = 0xFE04,    //display status register
    MR_DDR = 0xFE06     //display data register
};


//main loop
int main(int argc, const char* argv[])
{
    if (argc < 2)
    {
        printf("lc3 [image-file1] ...\n");
        exit(2);
    }

    for (int j=1; j<argc; ++j)
    {
        if (!read_image(argv[j]))
        {
            printf("Failed to load image: %s\n", argv[j]);
            exit(1);
        }
    }

    //setup
    signal(SIGINT, handle_interrupt);
    disable_input_buffering();

    //set Z flag, as only one condition flag should be set at a time
    reg[R_COND] = FL_ZRO;

    //set pc to starting position (0x3000)
    enum { PC_START = 0x3000 };
    reg[R_PC] = PC_START;

    int running = 1;
    while(running)
    {
        //fetch
        uint16_t instr = mem_read(reg[R_PC]++);
        uint16_t op = instr >> 12;

        //temp debugging
        //printf("PC: x%04X | Instruction: x%04X | Opcode: x%X | R0: x%04X\n", reg[R_PC] - 1, instr, op, reg[R_R0]);

        switch (op)
        {
            case OP_ADD:
            {
                uint16_t r0 = (instr >> 9) & 0x7;       //destination register
                uint16_t r1 = (instr >> 6) & 0x7;       //first operand (SR1)
                uint16_t imm_flag = (instr >> 5) & 0x1;     //check if in immediate mode

                if (imm_flag)
                {
                    uint16_t imm5 = sign_extend(instr & 0x1F, 5);
                    reg[r0] = reg[r1] + imm5;
                }
                else
                {
                    uint16_t r2 = instr & 0x7;
                    reg[r0] = reg[r1] + reg[r2];
                }

                update_flags(r0);
                break;
            }
            case OP_AND:
            {
                uint16_t r0 = (instr >> 9) & 0x7;
                uint16_t r1 = (instr >> 6) & 0x7;
                uint16_t imm_flag = (instr >> 5) & 0x1;

                if (imm_flag)
                {
                    uint16_t imm5 = sign_extend(instr & 0x1F, 5);
                    reg[r0] = reg[r1] & imm5;
                }
                else
                {
                    uint16_t r2 = instr & 0x7;
                    reg[r0] = reg[r1] & reg[r2];
                }

                update_flags(r0);
                break;
            }
            case OP_NOT:
            {
                uint16_t r0 = (instr >> 9) & 0x7;
                uint16_t r1 = (instr >> 6) & 0x7;

                reg[r0] = ~reg[r1];
                update_flags(r0);
                break;
            }
            case OP_BR:
            {
                uint16_t pc_offset = sign_extend(instr & 0x1FF, 9);
                uint16_t cond_flag = (instr >> 9) & 0x7;
                if (cond_flag & reg[R_COND]) reg[R_PC] += pc_offset;
                break;
            }
            case OP_JMP:
            {
                uint16_t r1 = (instr >> 6) & 0x7;
                reg[R_PC] = reg[r1];
                break;
            }
            case OP_JSR:
            {
                uint16_t long_flag = (instr >> 11) & 1;
                reg[R_R7] = reg[R_PC];

                if (long_flag)
                {
                    uint16_t long_pc_offset = sign_extend(instr & 0x7FF, 11);
                    reg[R_PC] += long_pc_offset;
                }
                else
                {
                    uint16_t r1 = (instr >> 6) & 0x7;
                    reg[R_PC] = reg[r1];
                }

                break;
            }
            case OP_LD:
            {
                uint16_t r0 = (instr >> 9) & 0x7;
                uint16_t pc_offset = sign_extend(instr & 0x1FF, 9);
                reg[r0] = mem_read(reg[R_PC] + pc_offset);

                update_flags(r0);
                break;
            }
            case OP_LDI:
            {
                uint16_t r0 = (instr >> 9) & 0x7;       //destination register DR
                uint16_t pc_offset = sign_extend(instr & 0x1FF, 9);     //pc offset 9
                reg[r0] = mem_read(mem_read(reg[R_PC] + pc_offset));    //add pc offset to current pc
                update_flags(r0);
                break;
            }
            case OP_LDR:
            {
                uint16_t r0 = (instr >> 9) & 0x7;
                uint16_t r1 = (instr >> 6) & 0x7;
                uint16_t offset = sign_extend(instr & 0x3F, 6);
                reg[r0] = mem_read(reg[r1] + offset);

                update_flags(r0);
                break;
            }
            case OP_LEA:
            {
                uint16_t r0 = (instr >> 9) & 0x7;
                uint16_t pc_offset = sign_extend(instr & 0x1FF, 9);
                reg[r0] = reg[R_PC] + pc_offset;

                //temp debugging
                //printf("LEA | PC: x%04X | Offset: x%04X | Result: x%04X\n", reg[R_PC], pc_offset, reg[r0]);
                update_flags(r0);
                break;
            }
            case OP_ST:
            {
                uint16_t r0 = (instr >> 9) & 0x7;
                uint16_t pc_offset = sign_extend(instr & 0x1FF, 9);
                mem_write(reg[R_PC] + pc_offset, reg[r0]);
                break;
            }
            case OP_STI:
            {
                uint16_t r0 = (instr >> 9) & 0x7;
                uint16_t pc_offset = sign_extend(instr & 0x1FF, 9);
                mem_write(mem_read(reg[R_PC] + pc_offset), reg[r0]);
                break;
            }
            case OP_STR:
            {
                uint16_t r0 = (instr >> 9) & 0x7;
                uint16_t r1 = (instr >> 6) & 0x7;
                uint16_t offset = sign_extend(instr & 0x3F, 6);
                mem_write(reg[r1] + offset, reg[r0]);
                break;
            }
            case OP_TRAP:
            {
                reg[R_R7] = reg[R_PC];

                switch(instr & 0xFF)
                {
                    case TRAP_GETC:
                    {
                        reg[R_R0] = (uint16_t)getchar();
                        update_flags(R_R0);
                        break;
                    }
                    case TRAP_OUT:
                    {
                        //temp debug
                        //printf("\nR0 decimal: %d\n", reg[R_R0]);
                        //printf("R0 hex: x%04X\n", reg[R_R0]);

                        putc((char)reg[R_R0], stdout);
                        fflush(stdout);
                        break;
                    }
                    case TRAP_PUTS:
                    {
                        uint16_t* c = memory + reg[R_R0];
                        //temp debugging
                        //printf("\n PUTS start address: x%04X\n", reg[R_R0]);
                        //for (int i=0; i<12; i++) printf("Memory[x%04X] = x%04X\n", (uint16_t)(reg[R_R0] + i), memory[(uint16_t)(reg[R_R0] + i)]);
                        while (*c)
                        {
                            putc((char)*c, stdout);
                            ++c;
                        }
                        fflush(stdout);
                        break;
                    }
                    case TRAP_IN:
                    {
                        printf("Enter a character: ");
                        char c = getchar();
                        putc(c, stdout);
                        fflush(stdout);
                        reg[R_R0] = (uint16_t)c;
                        update_flags(R_R0);
                        break;
                    }
                    case TRAP_PUTSP:
                    {
                        uint16_t* c = memory + reg[R_R0];

                        //temp debugging
                        //uint16_t address = reg[R_R0];
                        //printf("\nPUTSP | R0: x%04X\n", address);
                        //for (int i=0; i<6; i++) printf("Memory[x%04X]: x%04X\n", (uint16_t)(address + i), memory[(uint16_t)(address + i)]);

                        while(*c)
                        {
                            char char1 = (*c) & 0xFF;
                            putc(char1, stdout);
                            char char2 = (*c) >> 8;
                            if (char2) putc(char2, stdout);
                            ++c;
                        }
                        fflush(stdout);
                        break;
                    }
                    case TRAP_HALT:
                    {
                        puts("HALT");
                        fflush(stdout);
                        running = 0;
                        break;
                    }
                }
                break;
            }
            case OP_RES:
            case OP_RTI:
            default:
                abort();
                break;
        }
    }

    //shutdown
    restore_input_buffering();

    return 0;
}

//sign extend
uint16_t sign_extend(uint16_t x, int bit_count)
{
    if ((x >> (bit_count - 1)) & 1) x |= (0xFFFF << bit_count);
    return x;
}

//update flags
void update_flags(uint16_t r)
{
    if (reg[r] == 0) reg[R_COND] = FL_ZRO;
    else if (reg[r] >> 15) reg[R_COND] = FL_NEG;
    else reg[R_COND] = FL_POS;
}

void read_image_file(FILE* file)
{
    //origin tells where in memory to place image
    uint16_t origin;
    fread(&origin, sizeof origin, 1, file);
    origin = swap16(origin);

    //one fread call as max file size is known
    uint16_t max_read = MEMORY_MAX - origin;
    uint16_t* p = memory + origin;
    size_t read = fread(p, sizeof(uint16_t), max_read, file);

    while(read-- > 0)
    {
        *p = swap16(*p);
        ++p;
    }
}

uint16_t swap16(uint16_t x)
{
    return (x << 8) | (x >> 8);
}

int read_image(const char* image_path)
{
    FILE* file = fopen(image_path, "rb");
    if (!file) return 0;
    read_image_file(file);
    fclose(file);
    return 1;
}

void mem_write(uint16_t address, uint16_t val)
{
    if (address == MR_DDR)
    {
        putc((char)val, stdout);
        fflush(stdout);
    }
    else memory[address] = val;
}

uint16_t mem_read(uint16_t address)
{
    if (address == MR_KBSR)
    {
        if (check_key())
        {
            memory[MR_KBSR] = (1 << 15);
            memory[MR_KBDR] = getchar();
        }
        else memory[MR_KBSR] = 0;
    }

    if (address == MR_DSR) memory[MR_DSR] = (1 << 15);

    return memory[address];
}

void handle_interrupt(int signal)
{
    restore_input_buffering();
    printf("\n");
    exit(-2);
}