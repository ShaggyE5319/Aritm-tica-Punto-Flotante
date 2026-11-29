// ============================================================
// FASE E - EMULADOR del computador Spry 1.0
// Lenguaje: C++.
// Responsabilidad UNICA: ejecutar una imagen de memoria (.img)
// emulando RAM (4 KB), banco de 16 registros, ALU, registro de
// banderas y el ciclo Fetch-Decode-Execute de la Unidad de
// Control. Emite mensajes de etapa y muestra el resultado.
//
// NO ensambla, NO enlaza, NO preprocesa. Solo ejecuta codigo
// maquina Spry 1.0 ya cargado en RAM.
// ============================================================
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <cstdlib>
#include <string>
#include <fstream>
#include <sstream>
#include <iostream>

static const int RAM_SIZE = 4096;

// --- Opcodes (mismos de isa.h / Guia Tecnica) ---
enum {
    OP_NOP=0x0000,
    OP_ADD=0x0011, OP_SUB=0x0012, OP_MUL=0x0013, OP_DIV=0x0014, OP_MOD=0x0015,
    OP_ADDI=0x0016, OP_SUBI=0x0017, OP_MULI=0x0018, OP_INC=0x0019, OP_DEC=0x001A,
    OP_AND=0x0021, OP_OR=0x0022, OP_XOR=0x0023, OP_NOT=0x0024, OP_CMP=0x0025,
    OP_SHL=0x0026, OP_SHR=0x0027, OP_ANDI=0x0028, OP_ORI=0x0029, OP_TEST=0x002A,
    OP_LOAD=0x0031, OP_STORE=0x0032, OP_MOV=0x0033, OP_LOADA=0x0034,
    OP_STORER=0x0035, OP_PUSH=0x0036, OP_POP=0x0037, OP_LDI=0x0038,
    OP_JMP=0x0041, OP_JZ=0x0042, OP_JNZ=0x0043, OP_JG=0x0044, OP_JL=0x0045,
    OP_CALL=0x0046, OP_RET=0x0047, OP_HLT=0x0048,
    OP_IN=0x0051, OP_OUT=0x0052, OP_NET_SEND=0x0053, OP_NET_RECV=0x0054,
    OP_WAIT_I=0x0055, OP_INT_EN=0x0056,
    // Extension FPU (IEEE-754 doble precision)
    OP_FADD=0x0061, OP_FSUB=0x0062, OP_FMUL=0x0063, OP_FDIV=0x0064,
    OP_ITOF=0x0065, OP_FTOI=0x0066, OP_FCMP=0x0067, OP_FLDI=0x0068,
    OP_LEA=0x0069
};

// Formato -> longitud en bytes
static int opcode_bytes(unsigned op) {
    switch (op) {
        case OP_NOP: return 2;                                    // F1
        case OP_INC: case OP_DEC: case OP_NOT: case OP_PUSH:
        case OP_POP: case OP_RET: case OP_HLT: case OP_NET_SEND:
        case OP_NET_RECV: case OP_WAIT_I: case OP_INT_EN: return 3; // F2
        case OP_JMP: case OP_JZ: case OP_JNZ: case OP_JG:
        case OP_JL: case OP_CALL: return 4;                        // F6
        case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_MOD:
        case OP_AND: case OP_OR: case OP_XOR: case OP_CMP: case OP_SHL:
        case OP_SHR: case OP_TEST: case OP_MOV: case OP_LOADA:
        case OP_STORER:
        case OP_FADD: case OP_FSUB: case OP_FMUL: case OP_FDIV:
        case OP_ITOF: case OP_FTOI: case OP_FCMP: return 4;        // F3
        case OP_LOAD: case OP_STORE: return 5;                     // F5
        case OP_ADDI: case OP_SUBI: case OP_MULI: case OP_ANDI:
        case OP_ORI: case OP_LDI: case OP_IN: case OP_OUT:
        case OP_FLDI: case OP_LEA: return 5;                       // F4
        default: return 0;
    }
}

static const char* mnem(unsigned op) {
    switch(op){
        case OP_NOP:return"NOP";case OP_ADD:return"ADD";case OP_SUB:return"SUB";
        case OP_MUL:return"MUL";case OP_DIV:return"DIV";case OP_MOD:return"MOD";
        case OP_ADDI:return"ADDI";case OP_SUBI:return"SUBI";case OP_MULI:return"MULI";
        case OP_INC:return"INC";case OP_DEC:return"DEC";case OP_AND:return"AND";
        case OP_OR:return"OR";case OP_XOR:return"XOR";case OP_NOT:return"NOT";
        case OP_CMP:return"CMP";case OP_SHL:return"SHL";case OP_SHR:return"SHR";
        case OP_ANDI:return"ANDI";case OP_ORI:return"ORI";case OP_TEST:return"TEST";
        case OP_LOAD:return"LOAD";case OP_STORE:return"STORE";case OP_MOV:return"MOV";
        case OP_LOADA:return"LOADA";case OP_STORER:return"STORER";case OP_PUSH:return"PUSH";
        case OP_POP:return"POP";case OP_LDI:return"LDI";case OP_JMP:return"JMP";
        case OP_JZ:return"JZ";case OP_JNZ:return"JNZ";case OP_JG:return"JG";
        case OP_JL:return"JL";case OP_CALL:return"CALL";case OP_RET:return"RET";
        case OP_HLT:return"HLT";case OP_IN:return"IN";case OP_OUT:return"OUT";
        case OP_NET_SEND:return"NET_SEND";case OP_NET_RECV:return"NET_RECV";
        case OP_WAIT_I:return"WAIT_I";case OP_INT_EN:return"INT_EN";
        case OP_FADD:return"FADD";case OP_FSUB:return"FSUB";case OP_FMUL:return"FMUL";
        case OP_FDIV:return"FDIV";case OP_ITOF:return"ITOF";case OP_FTOI:return"FTOI";
        case OP_FCMP:return"FCMP";case OP_FLDI:return"FLDI";case OP_LEA:return"LEA";
        default:return"???";
    }
}

// --- Banderas FR ---
enum { FLAG_Z=0x01, FLAG_N=0x02, FLAG_C=0x04, FLAG_V=0x08, FLAG_I=0x10 };

struct CPU {
    uint64_t R[16];       // banco de registros (R13=SP, R14=LR, R15=ACC)
    uint16_t PC;          // 12 bits utiles
    uint8_t  FR;          // banderas
    bool     halted;
    uint8_t  ram[RAM_SIZE];
    long     ciclos;
    bool     verbose;
};

static const int SP = 13, LR = 14;

// --- Conversiones bit a bit entre uint64 y double (FPU) ---
static inline double  as_f64(uint64_t b){ double d; std::memcpy(&d,&b,8); return d; }
static inline uint64_t as_u64(double d){ uint64_t b; std::memcpy(&b,&d,8); return b; }

// --- ALU: aplica operacion y actualiza banderas Z,N,C,V ---
static void set_zn(CPU& c, uint64_t r) {
    c.FR &= ~(FLAG_Z | FLAG_N);
    if (r == 0) c.FR |= FLAG_Z;
    if (r & 0x8000000000000000ULL) c.FR |= FLAG_N;
}

// Lee una palabra big-endian de n bytes desde RAM[addr]
static uint64_t read_be(CPU& c, int addr, int n) {
    uint64_t v = 0;
    for (int i = 0; i < n; i++) v = (v << 8) | c.ram[(addr + i) & 0xFFF];
    return v;
}
static void write_be(CPU& c, int addr, int n, uint64_t v) {
    for (int i = 0; i < n; i++)
        c.ram[(addr + i) & 0xFFF] = (v >> ((n - 1 - i) * 8)) & 0xFF;
}

static void dump_regs(CPU& c) {
    std::printf("        [REGS] ");
    for (int i = 0; i < 16; i++)
        if (c.R[i]) std::printf("R%d=%lld ", i, (long long)c.R[i]);
    std::printf("| PC=%03X SP=%03X FR=%c%c%c%c%c\n",
        c.PC, (unsigned)(c.R[SP] & 0xFFF),
        (c.FR&FLAG_I)?'I':'-',(c.FR&FLAG_V)?'V':'-',(c.FR&FLAG_C)?'C':'-',
        (c.FR&FLAG_N)?'N':'-',(c.FR&FLAG_Z)?'Z':'-');
}

// Ejecuta un ciclo Fetch-Decode-Execute. Devuelve false si HLT.
static bool step(CPU& c) {
    // ---- FETCH ----
    uint16_t pc = c.PC;
    unsigned op = (unsigned)read_be(c, pc, 2);        // opcode = 16 bits
    int len = opcode_bytes(op);
    if (len == 0) {
        std::fprintf(stderr, "[EMU] opcode invalido 0x%04X en PC=%03X\n", op, pc);
        c.halted = true;
        return false;
    }
    uint64_t instr = read_be(c, pc, len);             // instruccion completa
    if (c.verbose)
        std::printf("  [FETCH]  PC=%03X  opcode=0x%04X (%s, %d bytes)\n",
                    pc, op, mnem(op), len);

    // ---- DECODE: extraer campos segun formato ----
    int rd=0, rf1=0, rf2=0, reg=0, dir=0;
    long imm=0;
    switch (len) {
        case 3: // F2: [opcode16][modo2][reg4][pad2]
            reg = (instr >> 2) & 0xF;
            break;
        case 4:
            if (op>=OP_JMP && op<=OP_CALL) {          // F6: [op16][dir12][pad4]
                dir = (instr >> 4) & 0xFFF;
            } else {                                   // F3: [op16][modos4][rd4][rf1 4][rf2 4]
                rd  = (instr >> 8) & 0xF;
                rf1 = (instr >> 4) & 0xF;
                rf2 =  instr        & 0xF;
            }
            break;
        case 5:
            if (op==OP_LOAD || op==OP_STORE) {         // F5: [op16][modo2][reg4][dir12][pad6]
                reg = (instr >> 18) & 0xF;
                dir = (instr >> 6)  & 0xFFF;
            } else {                                    // F4: [op16][modo2][rd4][inm16][pad2]
                rd  = (instr >> 18) & 0xF;
                imm = (instr >> 2)  & 0xFFFF;
            }
            break;
    }

    // ---- EXECUTE ----
    uint16_t next = (pc + len) & 0xFFF;               // PC de la siguiente instruccion
    auto& R = c.R;
    switch (op) {
        case OP_NOP: break;
        // Aritmetica
        case OP_ADD: R[rd]=R[rf1]+R[rf2]; set_zn(c,R[rd]); break;
        case OP_SUB: R[rd]=R[rf1]-R[rf2]; set_zn(c,R[rd]); break;
        case OP_MUL: R[rd]=R[rf1]*R[rf2]; set_zn(c,R[rd]); break;
        case OP_DIV: if(R[rf2]==0){std::fprintf(stderr,"[EMU] division por cero\n");c.halted=true;return false;}
                     R[rd]=(int64_t)R[rf1]/(int64_t)R[rf2]; set_zn(c,R[rd]); break;
        case OP_MOD: if(R[rf2]==0){std::fprintf(stderr,"[EMU] modulo por cero\n");c.halted=true;return false;}
                     R[rd]=(int64_t)R[rf1]%(int64_t)R[rf2]; set_zn(c,R[rd]); break;
        case OP_ADDI:R[rd]=R[rd]+(uint64_t)imm; set_zn(c,R[rd]); break;
        case OP_SUBI:R[rd]=R[rd]-(uint64_t)imm; set_zn(c,R[rd]); break;
        case OP_MULI:R[rd]=R[rd]*(uint64_t)imm; set_zn(c,R[rd]); break;
        case OP_INC: R[reg]=R[reg]+1; set_zn(c,R[reg]); break;
        case OP_DEC: R[reg]=R[reg]-1; set_zn(c,R[reg]); break;
        // Logicas
        case OP_AND: R[rd]=R[rf1]&R[rf2]; set_zn(c,R[rd]); break;
        case OP_OR:  R[rd]=R[rf1]|R[rf2]; set_zn(c,R[rd]); break;
        case OP_XOR: R[rd]=R[rf1]^R[rf2]; set_zn(c,R[rd]); break;
        case OP_NOT: R[reg]=~R[reg]; set_zn(c,R[reg]); break;
        case OP_CMP: { uint64_t r=R[rf1]-R[rf2]; set_zn(c,r);
                       c.FR &= ~(FLAG_C|FLAG_V);
                       if(R[rf1] < R[rf2]) c.FR|=FLAG_C;
                       if(((int64_t)R[rf1]<(int64_t)R[rf2]) != ((c.FR&FLAG_N)!=0)) {}
                     } break;
        case OP_SHL: R[rd]=R[rf1]<<(R[rf2]&63); set_zn(c,R[rd]); break;
        case OP_SHR: R[rd]=R[rf1]>>(R[rf2]&63); set_zn(c,R[rd]); break;
        case OP_ANDI:R[rd]=R[rd]&(uint64_t)imm; set_zn(c,R[rd]); break;
        case OP_ORI: R[rd]=R[rd]|(uint64_t)imm; set_zn(c,R[rd]); break;
        case OP_TEST:{ uint64_t r=R[rf1]&R[rf2]; set_zn(c,r);} break;
        // Memoria
        case OP_LOAD:  R[reg]=read_be(c,dir,8); break;
        case OP_STORE: write_be(c,dir,8,R[reg]); break;
        case OP_MOV:   R[rd]=R[rf1]; break;
        case OP_LOADA: R[rd]=read_be(c,(int)(R[rf1]&0xFFF),8); break;
        case OP_STORER:write_be(c,(int)(R[rf1]&0xFFF),8,R[rd]); break;
        case OP_PUSH:  R[SP]=(R[SP]-8)&0xFFF; write_be(c,(int)R[SP],8,R[reg]); break;
        case OP_POP:   R[reg]=read_be(c,(int)R[SP],8); R[SP]=(R[SP]+8)&0xFFF; break;
        case OP_LDI:   R[rd]=(uint64_t)(uint16_t)imm; break;
        // Control de flujo
        case OP_JMP:  next=dir; break;
        case OP_JZ:   if(c.FR&FLAG_Z) next=dir; break;
        case OP_JNZ:  if(!(c.FR&FLAG_Z)) next=dir; break;
        case OP_JG:   if(!(c.FR&FLAG_Z) && (((c.FR&FLAG_N)!=0)==((c.FR&FLAG_V)!=0))) next=dir; break;
        case OP_JL:   if(((c.FR&FLAG_N)!=0)!=((c.FR&FLAG_V)!=0)) next=dir; break;
        case OP_CALL: R[LR]=next; next=dir; break;
        case OP_RET:  next=(uint16_t)(R[LR]&0xFFF); break;
        case OP_HLT:  c.halted=true; break;
        // E/S
        case OP_IN:   { long v; std::printf("        [IN] puerto %ld -> introduce valor: ", imm);
                        if(std::scanf("%ld",&v)==1) R[rd]=(uint64_t)v; } break;
        case OP_OUT:
            if (imm == 1) /* puerto 1 = real */
                std::printf("        [OUT] (real)  %g\n", as_f64(R[rd]));
            else
                std::printf("        [OUT] (entero) %lld\n", (long long)R[rd]);
            break;
        case OP_INT_EN: c.FR|=FLAG_I; break;
        case OP_WAIT_I: break; // sin interrupciones externas en esta emulacion
        case OP_NET_SEND: std::printf("        [NET] envio %lld\n",(long long)R[reg]); break;
        case OP_NET_RECV: R[reg]=0; break;
        // --- FPU: aritmetica de punto flotante IEEE-754 ---
        case OP_FADD: R[rd]=as_u64(as_f64(R[rf1])+as_f64(R[rf2])); break;
        case OP_FSUB: R[rd]=as_u64(as_f64(R[rf1])-as_f64(R[rf2])); break;
        case OP_FMUL: R[rd]=as_u64(as_f64(R[rf1])*as_f64(R[rf2])); break;
        case OP_FDIV: R[rd]=as_u64(as_f64(R[rf1])/as_f64(R[rf2])); break;
        case OP_ITOF: R[rd]=as_u64((double)(int64_t)R[rf1]); break;
        case OP_FTOI: R[rd]=(uint64_t)(int64_t)as_f64(R[rf1]); break;
        case OP_FCMP: { double a=as_f64(R[rf1]), b=as_f64(R[rf2]);
                        c.FR &= ~(FLAG_Z|FLAG_N);
                        if(a==b) c.FR|=FLAG_Z;
                        if(a<b)  c.FR|=FLAG_N; } break;
        case OP_FLDI: R[rd]=as_u64((double)(int16_t)imm/1000.0); break;
        case OP_LEA:  R[rd]=(uint64_t)(imm & 0xFFF); break;   // direccion efectiva
        default: break;
    }

    if (c.verbose && op!=OP_HLT) {
        std::printf("  [EXEC]   %s", mnem(op));
        if (len==4 && op>=OP_JMP && op<=OP_CALL) std::printf(" -> 0x%03X", dir);
        std::printf("\n");
        dump_regs(c);
    }

    c.ciclos++;
    if (c.halted) {
        /* HLT: el PC queda apuntando a la propia instruccion HLT */
        if (op == OP_HLT) c.PC = pc;
        else              c.PC = next;
        return false;
    }
    c.PC = next;
    return true;
}

// --- Carga de imagen .img ---
static bool load_image(CPU& c, const std::string& path, int& entry) {
    std::ifstream in(path);
    if (!in) { std::fprintf(stderr,"[EMU] no se pudo abrir '%s'\n",path.c_str()); return false; }
    std::string line, sec;
    entry = 0;
    while (std::getline(in, line)) {
        std::istringstream ss(line);
        std::string tok;
        if (!(ss >> tok)) continue;
        if (tok=="SPRYIMG"||tok=="v1") continue;
        if (tok=="base")  { std::string b; ss>>b; continue; }
        if (tok=="entry") { std::string e; ss>>e; entry=(int)strtol(e.c_str(),nullptr,16); continue; }
        if (tok=="size")  { continue; }
        if (tok==".ram")  { sec=".ram"; continue; }
        if (tok==".end")  { break; }
        if (sec==".ram") {
            // tok = direccion hex, siguiente = byte hex
            int addr=(int)strtol(tok.c_str(),nullptr,16);
            std::string bh; if(ss>>bh){ c.ram[addr&0xFFF]=(uint8_t)strtol(bh.c_str(),nullptr,16);}
        }
    }
    return true;
}

int main(int argc, char** argv) {
    std::string img;
    bool verbose = true;
    long max_ciclos = 100000;
    std::string watch; // direcciones a mostrar al final: "0x105,0x106"
    std::string data;  // precarga de RAM: "0x100=3,0x108=7,..." (palabras 64b)
    std::string freg;  // registros a mostrar como real: "0,1,15"

    for (int i=1;i<argc;i++){
        std::string a=argv[i];
        if (a=="-q") verbose=false;
        else if (a=="-w" && i+1<argc) watch=argv[++i];
        else if (a=="-d" && i+1<argc) data=argv[++i];
        else if (a=="-f" && i+1<argc) freg=argv[++i];
        else if (a=="-m" && i+1<argc) max_ciclos=atol(argv[++i]);
        else if (img.empty()) img=a;
    }
    if (img.empty()){ std::fprintf(stderr,"uso: emulador <imagen.img> [-q] [-w 0xADDR,..] [-d 0xADDR=val,..] [-f R,..] [-m ciclos]\n"); return 1; }

    CPU c; std::memset(&c,0,sizeof(c));
    c.verbose=verbose;

    int entry=0;
    std::fprintf(stderr,"[EMU] cargando imagen '%s'...\n",img.c_str());
    if(!load_image(c,img,entry)) return 1;

    // Precarga de datos en RAM (palabras de 64 bits, big-endian)
    if(!data.empty()){
        std::stringstream ss(data); std::string item;
        while(std::getline(ss,item,',')){
            auto eq=item.find('=');
            if(eq==std::string::npos) continue;
            int addr=(int)strtol(item.substr(0,eq).c_str(),nullptr,0);
            long val =strtol(item.substr(eq+1).c_str(),nullptr,0);
            write_be(c,addr,8,(uint64_t)val);
            std::fprintf(stderr,"[EMU] dato precargado RAM[0x%03X] = %ld\n",addr&0xFFF,val);
        }
    }

    // Inicializacion de la CPU (seccion 7.2 paso 5)
    c.PC=(uint16_t)entry;
    c.R[SP]=0xFFF;        // SP inicial
    c.FR=0x00;            // limpiar banderas
    c.halted=false;

    std::fprintf(stderr,"[EMU] arranque: PC=0x%03X, SP=0xFFF, FR=0x00\n",c.PC);
    std::fprintf(stderr,"[EMU] iniciando ciclo Fetch-Decode-Execute...\n\n");

    while (!c.halted && c.ciclos < max_ciclos) {
        if (!step(c)) break;
    }

    std::printf("\n[EMU] ejecucion finalizada tras %ld ciclo(s).\n", c.ciclos);
    std::printf("[EMU] ===== ESTADO FINAL =====\n");
    for (int i=0;i<16;i++){
        const char* alias = (i==13)?" (SP)":(i==14)?" (LR)":(i==15)?" (ACC)":"";
        std::printf("   R%-2d = %lld%s\n", i, (long long)c.R[i], alias);
    }
    std::printf("   PC  = 0x%03X   FR = %c%c%c%c%c\n", c.PC,
        (c.FR&FLAG_I)?'I':'-',(c.FR&FLAG_V)?'V':'-',(c.FR&FLAG_C)?'C':'-',
        (c.FR&FLAG_N)?'N':'-',(c.FR&FLAG_Z)?'Z':'-');

    if(!freg.empty()){
        std::printf("[EMU] ===== REGISTROS COMO REAL (IEEE-754) =====\n");
        std::stringstream ss(freg); std::string item;
        while(std::getline(ss,item,',')){
            int r=atoi(item.c_str());
            if(r>=0 && r<16) std::printf("   R%-2d = %g\n", r, as_f64(c.R[r]));
        }
    }

    if(!watch.empty()){
        std::printf("[EMU] ===== MEMORIA OBSERVADA =====\n");
        std::stringstream ss(watch); std::string item;
        while(std::getline(ss,item,',')){
            int addr=(int)strtol(item.c_str(),nullptr,0);
            std::printf("   RAM[0x%03X] = %lld\n", addr&0xFFF,
                        (long long)read_be(c,addr,8));
        }
    }
    return 0;
}
