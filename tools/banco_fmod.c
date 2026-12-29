/* Ayudante de 32 bits (solo PC): usa las DLL de sonido del propio juego para sacar, desde la
 * copia de cada persona, los nombres de los sonidos y su audio sin comprimir. Solo lee el juego.
 *   banco_fmod <carpeta del juego> <carpeta de salida>
 * Escribe events.txt (GUID y ruta de cada evento) y N.wav por cada sonido del banco.
 * Con --medir toca los eventos que lea por la entrada y graba medida.wav. */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define FN(dll, ret, name, ...) ret (__stdcall *name)(__VA_ARGS__) = (void *)GetProcAddress(dll, #name); if (!name) die("falta " #name)
#define OK(x) do { int r_ = (x); if (r_) { fprintf(stderr, "FMOD %d en %s\n", r_, #x); exit(1); } } while (0)
static void die(const char *m) { fprintf(stderr, "%s\n", m); exit(1); }

/* Modo --medir: toca cada evento con el motor original a un archivo (sin altavoces), con varios
 * valores de sus parámetros, para saber volumen, reparto entre lados, tono y duración reales. */
static void medir(HMODULE studio, HMODULE low, const char *game, const char *out) {
    FN(studio, int, FMOD_Studio_System_Create, void **, unsigned);
    FN(studio, int, FMOD_Studio_System_GetLowLevelSystem, void *, void **);
    FN(studio, int, FMOD_Studio_System_Initialize, void *, int, unsigned, unsigned, void *);
    FN(studio, int, FMOD_Studio_System_LoadBankFile, void *, const char *, unsigned, void **);
    FN(studio, int, FMOD_Studio_System_GetEvent, void *, const char *, void **);
    FN(studio, int, FMOD_Studio_System_Update, void *);
    FN(studio, int, FMOD_Studio_System_Release, void *);
    FN(studio, int, FMOD_Studio_EventDescription_CreateInstance, void *, void **);
    FN(studio, int, FMOD_Studio_EventDescription_LoadSampleData, void *);
    FN(studio, int, FMOD_Studio_System_FlushSampleLoading, void *);
    FN(studio, int, FMOD_Studio_EventInstance_Start, void *);
    FN(studio, int, FMOD_Studio_EventInstance_Stop, void *, int);
    FN(studio, int, FMOD_Studio_EventInstance_Release, void *);
    FN(studio, int, FMOD_Studio_EventInstance_GetParameter, void *, const char *, void **);
    FN(studio, int, FMOD_Studio_ParameterInstance_SetValue, void *, float);
    FN(low, int, FMOD_System_SetOutput, void *, int);
    FN(low, int, FMOD_System_SetSoftwareFormat, void *, int, int, int);
    FN(low, int, FMOD_System_SetDSPBufferSize, void *, unsigned, int);
    char path[1024], wav[1024];
    void *sys, *core, *bank;
    OK(FMOD_Studio_System_Create(&sys, 0x00011018));
    OK(FMOD_Studio_System_GetLowLevelSystem(sys, &core));
    OK(FMOD_System_SetOutput(core, 5));                 /* WAVWRITER_NRT */
    OK(FMOD_System_SetSoftwareFormat(core, 48000, 3, 0)); /* estéreo */
    OK(FMOD_System_SetDSPBufferSize(core, 1024, 4));
    snprintf(wav, sizeof wav, "%s/medida.wav", out);
    OK(FMOD_Studio_System_Initialize(sys, 64, 4 /* actualizar aquí mismo */, 0, wav));
    snprintf(path, sizeof path, "%s/Content/Master Bank.bank", game);
    OK(FMOD_Studio_System_LoadBankFile(sys, path, 0, &bank));
    snprintf(path, sizeof path, "%s/Content/Master Bank.strings.bank", game);
    void *strings; OK(FMOD_Studio_System_LoadBankFile(sys, path, 0, &strings));
    snprintf(path, sizeof path, "%s/medidas.txt", out);
    FILE *f = fopen(path, "wb"); if (!f) die("no se puede escribir");
    /* Cada línea de la entrada estándar: <bloques> <evento>|<parámetro>=<valor>|... */
    char line[512]; unsigned long block = 0;
    while (fgets(line, sizeof line, stdin)) {
        line[strcspn(line, "\r\n")] = 0;
        char *p = strchr(line, ' '); if (!p) continue;
        int blocks = atoi(line);
        char copy[512]; strcpy(copy, p + 1);
        char *name = strtok(p + 1, "|"), *kv;
        void *desc, *inst;
        OK(FMOD_Studio_System_GetEvent(sys, name, &desc));
        OK(FMOD_Studio_EventDescription_LoadSampleData(desc));
        OK(FMOD_Studio_System_FlushSampleLoading(sys));
        OK(FMOD_Studio_EventDescription_CreateInstance(desc, &inst));
        while ((kv = strtok(NULL, "|"))) {
            char *eq = strchr(kv, '='); void *par; *eq = 0;
            OK(FMOD_Studio_EventInstance_GetParameter(inst, kv, &par));
            OK(FMOD_Studio_ParameterInstance_SetValue(par, (float)atof(eq + 1)));
        }
        fprintf(f, "%lu %d %s\n", block, blocks, copy);
        OK(FMOD_Studio_EventInstance_Start(inst));
        for (int i = 0; i < blocks; i++, block++) OK(FMOD_Studio_System_Update(sys));
        OK(FMOD_Studio_EventInstance_Stop(inst, 1));
        OK(FMOD_Studio_EventInstance_Release(inst));
        for (int i = 0; i < 16; i++, block++) OK(FMOD_Studio_System_Update(sys));
    }
    fclose(f);
    OK(FMOD_Studio_System_Release(sys));
}

int main(int argc, char **argv) {
    if (argc < 3) die("uso: banco_fmod <juego> <salida>");
    char path[1024];
    SetDllDirectoryA(argv[1]);
    HMODULE low = LoadLibraryA("fmod.dll"), studio = LoadLibraryA("fmodstudio.dll");
    if (!low || !studio) die("no se pueden abrir las DLL de sonido del juego");
    if (argc > 3 && !strcmp(argv[3], "--medir")) { medir(studio, low, argv[1], argv[2]); return 0; }
    FN(studio, int, FMOD_Studio_System_Create, void **, unsigned);
    FN(studio, int, FMOD_Studio_System_GetLowLevelSystem, void *, void **);
    FN(studio, int, FMOD_Studio_System_Initialize, void *, int, unsigned, unsigned, void *);
    FN(studio, int, FMOD_Studio_System_LoadBankFile, void *, const char *, unsigned, void **);
    FN(studio, int, FMOD_Studio_Bank_GetEventCount, void *, int *);
    FN(studio, int, FMOD_Studio_Bank_GetEventList, void *, void **, int, int *);
    FN(studio, int, FMOD_Studio_EventDescription_GetPath, void *, char *, int, int *);
    FN(studio, int, FMOD_Studio_EventDescription_GetID, void *, uint8_t *);
    FN(low, int, FMOD_System_SetOutput, void *, int);
    FN(low, int, FMOD_System_CreateSound, void *, const char *, unsigned, void *, void **);
    FN(low, int, FMOD_Sound_GetNumSubSounds, void *, int *);
    FN(low, int, FMOD_Sound_GetSubSound, void *, int, void **);
    FN(low, int, FMOD_Sound_GetFormat, void *, int *, int *, int *, int *);
    FN(low, int, FMOD_Sound_GetDefaults, void *, float *, int *);
    FN(low, int, FMOD_Sound_GetLength, void *, unsigned *, unsigned);
    FN(low, int, FMOD_Sound_SeekData, void *, unsigned);
    FN(low, int, FMOD_Sound_ReadData, void *, void *, unsigned, unsigned *);

    void *sys, *core, *bank, *strings;
    OK(FMOD_Studio_System_Create(&sys, 0x00011018));
    OK(FMOD_Studio_System_GetLowLevelSystem(sys, &core));
    OK(FMOD_System_SetOutput(core, 2)); /* sin sonido: nada sale por los altavoces */
    OK(FMOD_Studio_System_Initialize(sys, 32, 0, 0, NULL));
    snprintf(path, sizeof path, "%s/Content/Master Bank.bank", argv[1]);
    OK(FMOD_Studio_System_LoadBankFile(sys, path, 0, &bank));
    snprintf(path, sizeof path, "%s/Content/Master Bank.strings.bank", argv[1]);
    OK(FMOD_Studio_System_LoadBankFile(sys, path, 0, &strings));

    int n = 0, got = 0;
    OK(FMOD_Studio_Bank_GetEventCount(bank, &n));
    void **ev = malloc(n * sizeof *ev);
    OK(FMOD_Studio_Bank_GetEventList(bank, ev, n, &got));
    snprintf(path, sizeof path, "%s/events.txt", argv[2]);
    FILE *f = fopen(path, "wb");
    if (!f) die("no se puede escribir en la carpeta de salida");
    for (int i = 0; i < got; i++) {
        char name[256]; uint8_t id[16];
        OK(FMOD_Studio_EventDescription_GetPath(ev[i], name, sizeof name, NULL));
        OK(FMOD_Studio_EventDescription_GetID(ev[i], id));
        for (int k = 0; k < 16; k++) fprintf(f, "%02x", id[k]);
        fprintf(f, " %s\n", name);
    }
    fclose(f);

    /* El audio va en un bloque FSB5 dentro del banco: se abre como sonido aparte. */
    snprintf(path, sizeof path, "%s/Content/Master Bank.bank", argv[1]);
    f = fopen(path, "rb"); if (!f) die("no se puede leer el banco");
    fseek(f, 0, SEEK_END); long size = ftell(f); fseek(f, 0, SEEK_SET);
    char *data = malloc(size); if (fread(data, 1, size, f) != (size_t)size) die("lectura incompleta"); fclose(f);
    long at = 0; while (at + 4 < size && memcmp(data + at, "FSB5", 4)) at++;
    struct { int cbsize; unsigned length; char rest[512]; } info = {0};
    info.cbsize = 0x70; info.length = size - at; /* FMOD_CREATESOUNDEXINFO de 32 bits en 1.10 */
    void *fsb; int count = 0;
    OK(FMOD_System_CreateSound(core, data + at, 0x800 | 0x80, &info, &fsb)); /* OPENMEMORY | CREATESTREAM */
    OK(FMOD_Sound_GetNumSubSounds(fsb, &count));
    static char buf[65536];
    for (int i = 0; i < count; i++) {
        void *s; int channels = 0; float rate = 0; unsigned bytes = 0, done = 0;
        OK(FMOD_Sound_GetSubSound(fsb, i, &s));
        OK(FMOD_Sound_GetFormat(s, NULL, NULL, &channels, NULL));
        OK(FMOD_Sound_GetDefaults(s, &rate, NULL));
        OK(FMOD_Sound_GetLength(s, &bytes, 4)); /* FMOD_TIMEUNIT_PCMBYTES */
        OK(FMOD_Sound_SeekData(s, 0));
        snprintf(path, sizeof path, "%s/%d.wav", argv[2], i);
        f = fopen(path, "wb"); if (!f) die("no se puede escribir un sonido");
        unsigned hz = (unsigned)rate, bps = hz * channels * 2;
        uint8_t head[44] = "RIFF....WAVEfmt \x10\0\0\0\1\0";
        fwrite(head, 1, 44, f);
        while (done < bytes) {
            unsigned want = bytes - done < sizeof buf ? bytes - done : sizeof buf, read = 0;
            int r = FMOD_Sound_ReadData(s, buf, want, &read);
            fwrite(buf, 1, read, f); done += read;
            if (r || !read) break;
        }
        *(uint32_t *)(head + 4) = 36 + done; *(uint16_t *)(head + 22) = channels; *(uint32_t *)(head + 24) = hz;
        *(uint32_t *)(head + 28) = bps; *(uint16_t *)(head + 32) = channels * 2; *(uint16_t *)(head + 34) = 16;
        memcpy(head + 36, "data", 4); *(uint32_t *)(head + 40) = done;
        fseek(f, 0, SEEK_SET); fwrite(head, 1, 44, f); fclose(f);
        if (done != bytes) fprintf(stderr, "sonido %d: %u de %u bytes\n", i, done, bytes);
    }
    printf("%d eventos, %d sonidos\n", got, count);
    return 0;
}
