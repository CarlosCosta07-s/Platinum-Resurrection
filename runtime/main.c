/*
 * Platinum Resurrection.
 * Normal: abre a janela. Com PLAT_HEADLESS ou PLAT_SHOTS: roda sem janela e
 * imprime um relatório (argumento opcional: limite de desvios).
 */
#include <SDL.h>
#include <stdlib.h>
#include <string.h>
#include "host.h"
#include "sound.h"
#include "hw3d.h"
#include "camera.h"
#include "quality.h"
#include "ui.h"
#include "save_store.h"
#include "save_compat.h"
#include "prof.h"
#include "assets.h"
#include "audio_assets.h"
#include "native_menu.h"
#include "title_scene.h"
#include "card.h"
#include "dialog.h"
#include "options.h"
#include "settings.h"
#include "bindings.h"
#include "field_control.h"
#include "field_events.h"
#include "map_flow.h"

#define TRACE 16

uint32_t sym_addr(const char *name)
{
    for (unsigned i = 0; i < rt_sym_count; i++)
        if (!rt_syms[i].overlay && !strcmp(rt_syms[i].name, name)) return rt_syms[i].addr;
    return 0;
}

/* Como sym_addr, mas também procura nas sobreposições. */
static uint32_t sym_addr_any(const char *name)
{
    for (unsigned i = 0; i < rt_sym_count; i++)
        if (!strcmp(rt_syms[i].name, name)) return rt_syms[i].addr;
    return 0;
}

const char *sym_name(uint32_t addr)    /* NULL se não for início de função */
{
    unsigned lo = 0, hi = rt_sym_count;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (rt_syms[mid].addr < addr) lo = mid + 1; else hi = mid;
    }
    return lo < rt_sym_count && rt_syms[lo].addr == addr ? rt_syms[lo].name : NULL;
}

/* registro das últimas funções e das funções vistas pela primeira vez */
static uint32_t ring[TRACE];
static unsigned long long transfers, distinct;
static uint8_t seen[0x400000 / 2 / 8];
static int verbose, tracing;

static int intercept(Cpu *s)
{
    transfers++;
    plat_native_menu_observe(s->pc, s->r[0]);
    plat_field_control_observe(s->pc, s->r[0], hle_frames);
    plat_field_events_observe_context(s->pc, s->r[0], s->r[1],
                                      s->r[14], hle_frames);
    plat_field_events_observe(s->pc, s->r[0], s->r[1], s->r[2], hle_frames);
    plat_map_flow_observe(s->pc, s->r[0], s->r[1], hle_frames);
    plat_title_observe(s->pc, s->r[0]);
    plat_dialog_observe(s->pc, s->r[0]);
    plat_options_observe(s->pc, s->r[0]);
    plat_card_observe(s->pc, s->r[0]);
    if (tracing) {
        const char *name = sym_name(s->pc);
        if (name) {
            if (ring[(distinct + TRACE - 1) % TRACE] != s->pc) ring[distinct++ % TRACE] = s->pc;
            uint32_t bit = (s->pc & 0x3FFFFF) >> 1;
            if (!(seen[bit / 8] >> (bit % 8) & 1)) {
                seen[bit / 8] |= (uint8_t)(1 << (bit % 8));
                if (verbose) printf("  %08X %s\n", s->pc, name);
            }
        }
    }
    return hle_dispatch(s);
}

static void report(const Cpu *s, FILE *out)
{
    static const char *why[] = { "limite de desvios atingido", "parada pedida",
                                 "destino desconhecido", "instrução não suportada" };
    unsigned long unique = 0;
    for (size_t i = 0; i < sizeof seen; i++)
        for (int b = 0; b < 8; b++) unique += seen[i] >> b & 1;
    fprintf(out, "parou: %s em %08X (lr=%08X) após %llu desvios, %lu funções distintas\n",
            why[s->halted], s->pc, s->r[14], transfers, unique);
    fprintf(out, "quadros simulados: %lu\n", hle_frames);
    fprintf(out, "últimas funções:\n");
    for (unsigned long long i = distinct > TRACE ? distinct - TRACE : 0; i < distinct; i++)
        fprintf(out, "  %08X %s\n", ring[i % TRACE], sym_name(ring[i % TRACE]));
    fflush(out);
}

static void fail(int headless, const char *message)
{
    fprintf(stderr, "%s\n", message);
    if (!headless) SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Platinum Resurrection", message, NULL);
}

/* ROM: argumento (ou arraste sobre o programa), PLAT_ROM ou platinum.nds ao lado */
/* A mesma ROM fornece o código em RAM e a arte original da interface. */
static int load_rom(const char *path)
{
    if (!rom_load(path)) return 0;
    plat_assets_open(path);
    return 1;
}

static int find_rom(const char *arg)
{
    const char *env = getenv("PLAT_ROM");
    if (arg) return load_rom(arg);
    if (env) return load_rom(env);
    if (load_rom("platinum.nds")) return 1;
    char *base = SDL_GetBasePath(), path[2048];
    snprintf(path, sizeof path, "%splatinum.nds", base ? base : "");
    SDL_free(base);
    return load_rom(path);
}

static unsigned profiler_interval(void)
{
    const char *value = getenv("PLAT_PROFILE_EVERY");
    char *end = NULL;
    unsigned long requested;

    if (value == NULL || value[0] == '\0') return 120u;
    requested = strtoul(value, &end, 10);
    if (end == value || *end != '\0' || requested == 0 || requested > 60000ul) {
        return 120u;
    }
    return (unsigned)requested;
}

static void profiler_init(int headless)
{
    const char *enabled = getenv("PLAT_PROFILE");
    int result;

    if (enabled == NULL || enabled[0] == '\0' || strcmp(enabled, "0") == 0) {
        return;
    }

    result = headless ? SDL_Init(SDL_INIT_TIMER) : SDL_InitSubSystem(SDL_INIT_TIMER);
    if (result != 0) {
        fprintf(stderr, "PLAT_PROFILE: não foi possível iniciar o relógio SDL: %s\n",
                SDL_GetError());
        return;
    }

    eidos_prof_enable(profiler_interval());
}


static int save_store_init_host(void)
{
    const char *override = getenv("PLAT_SAVE_DIR");
    char *preference_path = NULL;
    const char *directory = override;

    if (!directory || !directory[0]) {
        preference_path = SDL_GetPrefPath("Platinum Resurrection", "Platinum Resurrection");
        directory = preference_path;
    }
    if (!directory || save_store_init(directory) != SAVE_STORE_OK) {
        fprintf(stderr, "[save] não foi possível preparar a pasta de saves: %s\n",
                directory ? directory : SDL_GetError());
        SDL_free(preference_path);
        return 0;
    }
    printf("[save] armazenamento preparado em: %s\n", directory);
    SDL_free(preference_path);
    return 1;
}


/* Preferências do port; variáveis de ambiente têm prioridade. */
static void load_settings(void)
{
    const char *override = getenv("PLAT_SAVE_DIR");
    char *preference = NULL;

    if (!override || !override[0])
        preference = SDL_GetPrefPath("Platinum Resurrection", "Platinum Resurrection");
    plat_settings_load(preference ? preference : override);
    plat_bindings_load(preference ? preference : override);
    SDL_free(preference);
    if (getenv("PLAT_3D_SCALE"))
        plat_setting_override(PLAT_SET_SCALE_3D, (int)plat_quality_scale() - 1);
    if (getenv("PLAT_CAMERA"))
        plat_setting_override(PLAT_SET_CAMERA, (int)plat_camera_preset());
    if (getenv("PLAT_FILTER"))
        plat_setting_override(PLAT_SET_FILTER, !strcmp(getenv("PLAT_FILTER"), "linear"));
    if (getenv("PLAT_LAYOUT")) {
        const char *layout = getenv("PLAT_LAYOUT");
        int dual = !strcmp(layout, "dual") || !strcmp(layout, "two") ||
                   !strcmp(layout, "2");
        plat_setting_override(PLAT_SET_LAYOUT, dual);
    }
    plat_quality_set((unsigned)plat_setting(PLAT_SET_SCALE_3D) + 1u);
    plat_camera_set((unsigned)plat_setting(PLAT_SET_CAMERA));
    plat_ui_set_single(plat_setting(PLAT_SET_LAYOUT) == 0);
}

static int initial_save_slot(unsigned *slot)
{
    const char *value = getenv("PLAT_SAVE_SLOT");
    char *end = NULL;
    unsigned long selected;

    if (!slot) return 0;
    if (!value || !value[0]) {
        *slot = 1;
        return 1;
    }
    selected = strtoul(value, &end, 10);
    if (end == value || *end != '\0' || selected < 1 || selected > 4)
        return 0;
    *slot = (unsigned)selected;
    return 1;
}

int main(int argc, char **argv)
{
    static Cpu cpu;
    int headless = getenv("PLAT_HEADLESS") || getenv("PLAT_SHOTS");
    const char *rom_arg = NULL;
    unsigned long long limit = 20000000ull;
    for (int i = 1; i < argc; i++) {
        if (headless && argv[i][0] && strspn(argv[i], "0123456789") == strlen(argv[i]))
            limit = strtoull(argv[i], 0, 10);
        else
            rom_arg = argv[i];
    }
    if (!find_rom(rom_arg) || !mem_init()) {
        fail(headless, "ROM não encontrada ou não suportada.\n\nArraste a ROM de Pokemon Platinum "
                       "(USA Rev 1) sobre o programa, ou coloque-a ao lado dele com o nome platinum.nds.");
        return 2;
    }
    /* Audio resources are parsed from the supplied ROM; playback is a later stage. */
    (void)plat_audio_assets_init();
    if (!save_store_init_host()) {
        fail(headless, "Não foi possível inicializar o armazenamento de saves.");
        return 2;
    }

    if (headless) {
        SaveCompatResult result = save_compat_init_from_environment();
        if (result != SAVE_COMPAT_OK) {
            fail(1, "Não foi possível carregar o slot de save solicitado.");
            return 2;
        }
    } else {
        unsigned initial_slot, selected_slot = 1;
        if (!initial_save_slot(&initial_slot)) {
            fail(0, "PLAT_SAVE_SLOT deve ser um valor entre 1 e 4.");
            return 2;
        }
        if (!window_open()) {
            fail(0, SDL_GetError());
            return 2;
        }
        if (!window_save_menu(initial_slot, &selected_slot)) {
            return 0;
        }
        SaveCompatResult result =
            save_compat_init((SaveStoreSlot)(selected_slot - 1u));
        if (result != SAVE_COMPAT_OK) {
            fail(0, "O slot selecionado não pôde ser carregado. Verifique os arquivos de save.");
            return 2;
        }
        printf("[save] slot manual %u selecionado.\n", selected_slot);
    }

    g3d_hw_reset();                /* FIFO, registradores e rasterizador 3D */
    plat_quality_init();           /* escala interna 3D (PLAT_3D_SCALE) */
    plat_camera_init();            /* presets de enquadramento */
    load_settings();
    plat_camera_apply(plat_ui_single_enabled());
    plat_sound_init(headless);
    atexit(plat_sound_shutdown);
    hle_init();
    plat_native_menu_init(sym_addr("StartMenu_Main"),
                          sym_addr("Menu_ProcessInput"),
                          sym_addr("Menu_ProcessInputWithSound"),
                          sym_addr("ListMenu_ProcessInput"));
    /* Tabelas de dados não estão em rt_syms (só código): endereços do xMAP
     * para a ROM suportada (EUA rev 1). */
    plat_native_menu_set_item_table(0x020F0CC4u);     /* sItemArchiveIDs */
    plat_native_menu_set_field_entry(sym_addr("HandleInputsEventsAndProcesses"));
    plat_field_control_init(sym_addr("HandleInputsEventsAndProcesses"));
    plat_field_events_init(sym_addr("HandleInputsEventsAndProcesses"),
                           sym_addr("ScriptManager_Set"),
                           sym_addr("ScriptManager_Start"),
                           sym_addr("ScriptManager_Change"),
                           sym_addr_any("FieldTask_RunScript"),
                           sym_addr_any("FieldInput_Process"),
                           sym_addr("FieldSystem_RunInitScript"));
    {
        const PlatFieldEventDetailSymbols detail_symbols = {
            sym_addr_any("Field_CheckSign"),
            sym_addr_any("Field_CheckCoordEvent"),
            sym_addr_any("Field_ProcessStep"),
            sym_addr_any("FieldSystem_TrySetVillaFurnitureScript"),
            sym_addr_any("FieldEvent_GetInteractedBgEventScript"),
            sym_addr_any("HoneyTree_TryInteract"),
            sym_addr_any("Field_TileBehaviorToScript")
        };
        plat_field_events_set_detail_symbols(&detail_symbols);
    }
    plat_map_flow_init(sym_addr("HandleInputsEventsAndProcesses"),
                       sym_addr_any("FieldTransition_FinishMap"),
                       sym_addr_any("FieldTransition_StartMap"),
                       sym_addr_any("FieldTask_ChangeMapByLocation"));
    plat_card_init(sym_addr_any("TrainerCaseApp_Main"));
    plat_options_init(sym_addr_any("OptionsMenu_Main"));
    plat_dialog_init(sym_addr("Window_DrawMessageBoxWithScrollCursor"),
                     sym_addr("Window_EraseMessageBox"),
                     sym_addr("Window_Remove"));
    plat_dialog_init_save_info(sym_addr_any("SaveInfoWindow_Draw"),
                               sym_addr_any("SaveInfoWindow_Erase"));
    plat_title_init(sym_addr_any("TitleScreen_Main"), sym_addr_any("MainMenu_Main"));
    if (!sym_addr("StartMenu_Main"))
        fprintf(stderr, "[ui] símbolo StartMenu_Main ausente; substituição do menu de pausa desativada.\n");
    if (!sym_addr("Menu_ProcessInput") && !sym_addr("Menu_ProcessInputWithSound"))
        fprintf(stderr, "[ui] símbolos Menu_ProcessInput ausentes; menus simples permanecem na apresentação original.\n");
    if (!sym_addr("ListMenu_ProcessInput"))
        fprintf(stderr, "[ui] símbolo ListMenu_ProcessInput ausente; listas roláveis permanecem na apresentação original.\\n");
    verbose = getenv("PLAT_TRACE") != NULL;
    tracing = 1;
    setvbuf(stdout, NULL, _IOLBF, BUFSIZ);
    profiler_init(headless);

    cpu.ctrl = 0xD3;               /* SVC, interrupções desligadas */
    cpu.pc = 0x02000800u;
    rt_intercept = intercept;
    while (!cpu.halted && (!headless || transfers < limit)) {
        unsigned long long left = headless ? limit - transfers : 1000000;
        rt_run(&cpu, left > 1000000 ? 1000000 : (unsigned long)left);
    }

    report(&cpu, stdout);
    if (!headless) {                /* guardar o que houve, para corrigir */
        FILE *log = fopen("platinum-erro.txt", "w");
        if (log) { report(&cpu, log); fclose(log); }
        fail(0, "O jogo chegou a um ponto que o port ainda nao suporta.\n"
                "Envie o arquivo platinum-erro.txt para correcao.");
        return 1;
    }
    return 0;
}
