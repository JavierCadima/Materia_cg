// ============================================================================
// hello-trig.cpp
// Renderização em tempo real (real-time) usando a API Vulkan e classes C++17:
//   - Fundo escuro limpo pelo RenderPass
//   - Triângulo RGB interpolado desenhado primeiro com alta opacidade
//     (triangleAlpha = 0.95), garantindo que ele seja o elemento mais visível
//   - Letra "J" (inicial de Javier) desenhada por cima com baixa opacidade
//     (letterAlpha = 0.20) via Alpha Blending em hardware (Porter-Duff Over),
//     aparecendo como sobreposição translúcida sutil sem ofuscar o triângulo
//
// Arquitetura de Regras de Construção e Subsistemas Vulkan (classes C++17):
//   - x11::X11Window          : Gerencia janela X11/XWayland via dlopen() (RAII)
//   - Vertex                  : Vértice 2D + cor RGBA e descritores Vulkan
//   - OpacityVisibilityRule   : Regra de opacidade e invariante de visibilidade
//   - AspectRatioRule         : Regra de preservação de proporção 1:1 da cena
//   - BlendRule               : Regra da equação de Alpha Blending Porter-Duff
//   - RenderableShape         : Classe base abstrata para primitivas 2D
//   - RgbTriangleShape        : Regra de construção do triângulo RGB interpolado
//   - LetterJShape            : Regra de construção geométrica da letra "J"
//   - SceneComposer           : Regra de composição em camadas (Algoritmo do Pintor)
//   - QueueFamilyIndices      : Índices de filas gráficas e de apresentação
//   - VulkanContext           : Instância, superfície, GPU física, device e filas
//   - VulkanSwapchain         : Swapchain, ImageViews e Framebuffers
//   - GraphicsPipeline        : RenderPass, Shaders SPIR-V, Blending e Pipeline
//   - VertexBuffer            : Alocação e envio de vértices para memória da GPU
//   - TriangleJApp            : Orquestrador em tempo real e sincronização CPU/GPU
// ============================================================================

#include <vulkan/vulkan.h>

#include <dlfcn.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <memory>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

// ----------------------------------------------------------------------------
// Declarações mínimas da Xlib (X11) carregadas dinamicamente via dlopen().
// Para que serve: permite abrir uma janela gráfica no Linux/WSLg sem exigir
//   pacotes extras de desenvolvimento (-dev) como GLFW, SDL ou libx11-dev.
// Como funciona: define apenas os tipos escalares e a union XEvent compatíveis
//   com a ABI padrão da biblioteca compartilhada "libX11.so.6", antes de
//   incluir <vulkan/vulkan_xlib.h>.
// ----------------------------------------------------------------------------
struct _XDisplay;                 // Tipo opaco que representa a conexão ao servidor X11
using Display = _XDisplay;        // Ponteiro/alias usado pelas funções Xlib e Vulkan Xlib
using Window = unsigned long;     // Identificador numérico (XID) de uma janela no servidor X
using VisualID = unsigned long;   // Identificador do modo visual de cor da tela X11
using Atom = unsigned long;       // Identificador inteiro de string internada no X11 (ex.: WM_DELETE_WINDOW)
using KeySym = unsigned long;     // Código simbólico independente de teclado (ex.: Escape, Q)
using Bool = int;                 // Tipo booleano da API C da Xlib (0 = falso, != 0 = verdadeiro)

#include <vulkan/vulkan_xlib.h>

namespace x11 {

// ----------------------------------------------------------------------------
// Máscaras de eventos do servidor X11 para XSelectInput.
// Para que servem: filtram quais eventos o servidor X11 deve enviar à janela.
// Como funciona: cada bit habilita uma categoria de evento na fila XEvent.
// ----------------------------------------------------------------------------
constexpr long kKeyPressMask = (1L << 0);         // Habilita eventos de tecla pressionada
constexpr long kButtonPressMask = (1L << 2);      // Habilita eventos de clique/roda do mouse
constexpr long kButtonReleaseMask = (1L << 3);    // Habilita eventos de soltura do mouse
constexpr long kPointerMotionMask = (1L << 6);    // Habilita eventos de movimento do mouse
constexpr long kExposureMask = (1L << 15);        // Habilita notificação de exposição/redesenho
constexpr long kStructureNotifyMask = (1L << 17); // Habilita notificação de redimensionamento

// ----------------------------------------------------------------------------
// Códigos numéricos dos tipos de evento XEvent tratados em pollEvents().
// Para que servem: identificam o campo ativo da union XEvent recebida.
// Como funciona: correspondem às constantes oficiais do protocolo X11.
// ----------------------------------------------------------------------------
constexpr int kKeyPress = 2;         // Evento de pressionamento de tecla (usa ev.xkey)
constexpr int kButtonPress = 4;      // Evento de botão/roda do mouse pressionado (usa ev.xbutton)
constexpr int kButtonRelease = 5;    // Evento de botão do mouse solto (usa ev.xbutton)
constexpr int kMotionNotify = 6;     // Evento de movimento do ponteiro (usa ev.xmotion)
constexpr int kConfigureNotify = 22; // Evento de mudança de tamanho/posição (usa ev.xconfigure)
constexpr int kClientMessage = 33;   // Mensagem do Window Manager, como fechar (usa ev.xclient)

// ----------------------------------------------------------------------------
// Códigos KeySym padrão do protocolo X11 para teclas de saída.
// Para que servem: permitem encerrar o loop em tempo real via teclado.
// Como funciona: comparados ao retorno de XLookupKeysym(&ev.xkey, 0).
// ----------------------------------------------------------------------------
constexpr KeySym kKeyEscape = 0xFF1B; // Tecla ESC
constexpr KeySym kKeyQ = 0x0071;      // Tecla 'q' minúscula
constexpr KeySym kKeyUpperQ = 0x0051; // Tecla 'Q' maiúscula
constexpr KeySym kKeyLeft = 0xFF51;   // Seta esquerda (gira câmera)
constexpr KeySym kKeyUp = 0xFF52;     // Seta cima (inclina câmera)
constexpr KeySym kKeyRight = 0xFF53;  // Seta direita (gira câmera)
constexpr KeySym kKeyDown = 0xFF54;   // Seta baixo (inclina câmera)
constexpr KeySym kKeyPlus = 0x002B;   // Tecla '+' (zoom in)
constexpr KeySym kKeyEqual = 0x003D;  // Tecla '=' (zoom in sem Shift)
constexpr KeySym kKeyMinus = 0x002D;  // Tecla '-' (zoom out)
constexpr KeySym kKeyR = 0x0072;      // Tecla 'r' (reseta câmera)

// ----------------------------------------------------------------------------
// Union compatível com a ABI padrão da XEvent da Xlib.
// Para que serve: armazenar qualquer evento genérico retornado por XNextEvent().
// Como funciona: o primeiro campo `type` indica qual membro da union contém
//   dados válidos (`xkey`, `xconfigure` ou `xclient`), enquanto `pad[24]`
//   reserva exatamente 192 bytes (em arquiteturas 64-bit) para coincidir com a
//   struct nativa da libX11.
// ----------------------------------------------------------------------------
union XEvent {
    int type; // Discriminador de tipo do evento X11
    struct {
        int type;                // Código do evento (kKeyPress)
        unsigned long serial;    // Número de sequência da requisição no X11
        Bool send_event;         // Indica se o evento foi sintetizado por outro cliente
        Display* display;        // Conexão X11 de origem
        Window window;           // Janela que recebeu a tecla
        Window root;             // Janela raiz da tela
        Window subwindow;        // Subjanela sob o cursor, se houver
        unsigned long time;      // Timestamp em milissegundos no servidor X
        int x, y;                // Posição do ponteiro relativa à janela
        int x_root, y_root;      // Posição do ponteiro relativa à tela raiz
        unsigned int state;      // Máscara de modificadores (Shift, Ctrl, etc.)
        unsigned int keycode;    // Código físico da tecla pressionada
        Bool same_screen;        // Indica se está na mesma tela da janela raiz
    } xkey;
    struct {
        int type;                // Código do evento (kConfigureNotify)
        unsigned long serial;    // Número de sequência da requisição no X11
        Bool send_event;         // Indica evento sintético
        Display* display;        // Conexão X11 de origem
        Window event;            // Janela que selecionou o evento
        Window window;           // Janela reconfigurada
        int x, y;                // Nova posição X/Y da janela
        int width, height;       // Nova largura e altura úteis da janela em pixels
        int border_width;        // Espessura da borda em pixels
        Window above;            // Janela irmã imediatamente abaixo na pilha
        Bool override_redirect;  // Indica se ignora o Window Manager
    } xconfigure;
    struct {
        int type;                // Código do evento (kClientMessage)
        unsigned long serial;    // Número de sequência da requisição no X11
        Bool send_event;         // Indica evento sintético
        Display* display;        // Conexão X11 de origem
        Window window;           // Janela alvo da mensagem
        Atom message_type;       // Átomo que identifica o protocolo (ex.: WM_PROTOCOLS)
        int format;              // Largura dos elementos de `data` (8, 16 ou 32 bits)
        union {
            char b[20];          // Carga útil em bytes (formato 8)
            short s[10];         // Carga útil em inteiros de 16 bits (formato 16)
            long l[5];           // Carga útil em longs (formato 32; l[0] guarda o Atom)
        } data;
    } xclient;
    struct {
        int type;
        unsigned long serial;
        Bool send_event;
        Display* display;
        Window window;
        Window root;
        Window subwindow;
        unsigned long time;
        int x, y;
        int x_root, y_root;
        unsigned int state;
        unsigned int button;     // Botão pressionado (1=esq, 4=scroll up, 5=scroll down)
        Bool same_screen;
    } xbutton;
    struct {
        int type;
        unsigned long serial;
        Bool send_event;
        Display* display;
        Window window;
        Window root;
        Window subwindow;
        unsigned long time;
        int x, y;                // Posição atual do ponteiro para arrasto 3D
        int x_root, y_root;
        unsigned int state;
        char is_hint;
        Bool same_screen;
    } xmotion;
    long pad[24]; // Preenchimento de 192 bytes para compatibilidade binária com libX11
};

// ----------------------------------------------------------------------------
// Carrega dinamicamente o ponteiro de uma função da biblioteca compartilhada.
// Para que serve: resolver símbolos da libX11 em tempo de execução sem linkagem
//   estática contra `-lX11`.
// Como funciona: chama dlsym() e copia os bytes do ponteiro retornado para
//   `outFn` usando std::memcpy, evitando casts diretos de `void*` para ponteiro
//   de função (proibidos sob `-Wpedantic` em C++17).
// ----------------------------------------------------------------------------
template <typename Fn>
void loadSymbol(void* lib, const char* name, Fn& outFn) {
    void* sym = dlsym(lib, name);
    if (!sym) {
        throw std::runtime_error(std::string("Símbolo X11 não encontrado: ") + name);
    }
    static_assert(sizeof(Fn) == sizeof(void*), "Tamanho inesperado de ponteiro de função");
    std::memcpy(&outFn, &sym, sizeof(Fn));
}

// ----------------------------------------------------------------------------
// Classe RAII que encapsula a conexão com o servidor X11 e a janela gráfica.
// Para que serve: abrir uma janela nativa visível na tela, capturar eventos de
//   teclado/redimensionamento/fechamento sem bloquear o loop gráfico e liberar
//   todos os handles X11 automaticamente ao sair do escopo.
// Como funciona: carrega `libX11.so.6` via dlopen(), resolve os ponteiros de
//   função da Xlib, cria a janela com XCreateSimpleWindow(), registra o átomo
//   `WM_DELETE_WINDOW` para interceptar o botão de fechar e realiza o cleanup
//   ordenado no destrutor (~X11Window).
// ----------------------------------------------------------------------------
class X11Window {
public:
    // Construtor padrão.
    // Para que serve: inicializar uma instância vazia pronta para receber create().
    X11Window() = default;

    // Destrutor RAII.
    // Para que serve: garantir liberação automática de janela, display e biblioteca.
    // Como funciona: delega para destroy(), que é idempotente.
    ~X11Window() { destroy(); }

    X11Window(const X11Window&) = delete;
    X11Window& operator=(const X11Window&) = delete;

    // Abre a janela gráfica X11 com largura `w`, altura `h` e título `title`.
    // Para que serve: criar a superfície visual onde a swapchain Vulkan desenhará.
    // Como funciona: carrega `libX11.so.6`, resolve as 15 funções necessárias,
    //   conecta ao DISPLAY padrão, cria e mapeia a janela no gerenciador de
    //   janelas e força o envio imediato dos comandos via XFlush().
    void create(uint32_t w, uint32_t h, const char* title) {
        width_ = w;
        height_ = h;

        lib_ = dlopen("libX11.so.6", RTLD_LAZY);
        if (!lib_) {
            throw std::runtime_error(
                "Não foi possível carregar libX11.so.6 para abrir a janela.");
        }

        loadSymbol(lib_, "XOpenDisplay", openDisplay_);
        loadSymbol(lib_, "XDefaultScreen", defaultScreen_);
        loadSymbol(lib_, "XRootWindow", rootWindow_);
        loadSymbol(lib_, "XCreateSimpleWindow", createSimpleWindow_);
        loadSymbol(lib_, "XStoreName", storeName_);
        loadSymbol(lib_, "XSelectInput", selectInput_);
        loadSymbol(lib_, "XInternAtom", internAtom_);
        loadSymbol(lib_, "XSetWMProtocols", setWMProtocols_);
        loadSymbol(lib_, "XMapWindow", mapWindow_);
        loadSymbol(lib_, "XFlush", flush_);
        loadSymbol(lib_, "XPending", pending_);
        loadSymbol(lib_, "XNextEvent", nextEvent_);
        loadSymbol(lib_, "XLookupKeysym", lookupKeysym_);
        loadSymbol(lib_, "XDestroyWindow", destroyWindow_);
        loadSymbol(lib_, "XCloseDisplay", closeDisplay_);

        display_ = openDisplay_(nullptr);
        if (!display_) {
            throw std::runtime_error(
                "Falha ao conectar ao servidor X11 (verifique a variável DISPLAY).");
        }

        const int screen = defaultScreen_(display_);
        const Window root = rootWindow_(display_, screen);

        window_ = createSimpleWindow_(display_, root, 0, 0, width_, height_, 0, 0, 0);
        storeName_(display_, window_, title);
        selectInput_(display_, window_,
                     kExposureMask | kKeyPressMask | kStructureNotifyMask |
                     kButtonPressMask | kButtonReleaseMask | kPointerMotionMask);

        // Intercepta o clique no botão de fechar (X) da janela em vez de matar o processo.
        wmDeleteWindow_ = internAtom_(display_, "WM_DELETE_WINDOW", 0);
        setWMProtocols_(display_, window_, &wmDeleteWindow_, 1);

        mapWindow_(display_, window_);
        flush_(display_);
    }

    // Processa todos os eventos pendentes da janela sem bloquear o render loop.
    // Para que serve: manter a janela responsiva em tempo real.
    // Como funciona: consulta XPending() em laço não-bloqueante e lê cada
    //   evento com XNextEvent(), atualizando `shouldClose_` (ESC/Q/botão X)
    //   e `width_`/`height_`/`resized_` (redimensionamento).
    void pollEvents() {
        while (pending_(display_) > 0) {
            XEvent ev{};
            nextEvent_(display_, &ev);

            if (ev.type == kClientMessage) {
                if (static_cast<Atom>(ev.xclient.data.l[0]) == wmDeleteWindow_) {
                    shouldClose_ = true;
                }
            } else if (ev.type == kConfigureNotify) {
                const uint32_t newW = static_cast<uint32_t>(std::max(1, ev.xconfigure.width));
                const uint32_t newH = static_cast<uint32_t>(std::max(1, ev.xconfigure.height));
                if (newW != width_ || newH != height_) {
                    width_ = newW;
                    height_ = newH;
                    resized_ = true;
                }
            } else if (ev.type == kKeyPress) {
                const KeySym key = lookupKeysym_(&ev.xkey, 0);
                if (key == kKeyEscape || key == kKeyQ || key == kKeyUpperQ) {
                    shouldClose_ = true;
                } else if (key == kKeyLeft) {
                    yaw_ -= 0.1f;
                } else if (key == kKeyRight) {
                    yaw_ += 0.1f;
                } else if (key == kKeyUp) {
                    pitch_ = std::max(-1.45f, pitch_ - 0.1f);
                } else if (key == kKeyDown) {
                    pitch_ = std::min(1.45f, pitch_ + 0.1f);
                } else if (key == kKeyPlus || key == kKeyEqual) {
                    zoom_ = std::max(0.6f, zoom_ * 0.9f);
                } else if (key == kKeyMinus) {
                    zoom_ = std::min(8.0f, zoom_ * 1.1f);
                } else if (key == kKeyR) {
                    yaw_ = 0.0f;
                    pitch_ = 0.0f;
                    zoom_ = 2.2f;
                }
            } else if (ev.type == kButtonPress) {
                if (ev.xbutton.button == 1) {
                    dragging_ = true;
                    lastMouseX_ = ev.xbutton.x;
                    lastMouseY_ = ev.xbutton.y;
                } else if (ev.xbutton.button == 4) {
                    zoom_ = std::max(0.6f, zoom_ * 0.9f);
                } else if (ev.xbutton.button == 5) {
                    zoom_ = std::min(8.0f, zoom_ * 1.1f);
                }
            } else if (ev.type == kButtonRelease) {
                if (ev.xbutton.button == 1) {
                    dragging_ = false;
                }
            } else if (ev.type == kMotionNotify) {
                if (dragging_) {
                    const int dx = ev.xmotion.x - lastMouseX_;
                    const int dy = ev.xmotion.y - lastMouseY_;
                    lastMouseX_ = ev.xmotion.x;
                    lastMouseY_ = ev.xmotion.y;
                    yaw_ += static_cast<float>(dx) * 0.01f;
                    pitch_ = std::clamp(pitch_ + static_cast<float>(dy) * 0.01f, -1.45f, 1.45f);
                }
            }
        }
    }

    // Destrói a janela, fecha a conexão X11 e descarrega libX11.so.6.
    // Para que serve: liberar todos os recursos de sistema operacional sem vazamentos.
    // Como funciona: verifica cada handle antes de destruir e zera os ponteiros
    //   para evitar dupla liberação.
    void destroy() {
        if (display_) {
            if (window_) {
                destroyWindow_(display_, window_);
                window_ = 0;
            }
            closeDisplay_(display_);
            display_ = nullptr;
        }
        if (lib_) {
            dlclose(lib_);
            lib_ = nullptr;
        }
    }

    // Retorna o ponteiro Display* da conexão X11 (usado em VkXlibSurfaceCreateInfoKHR).
    Display* display() const { return display_; }

    // Retorna o identificador Window da janela X11 (usado em VkXlibSurfaceCreateInfoKHR).
    Window window() const { return window_; }

    // Retorna a largura atual da janela em pixels.
    uint32_t width() const { return width_; }

    // Retorna a altura atual da janela em pixels.
    uint32_t height() const { return height_; }

    // Atualiza dinamicamente o título da janela do renderizador em tempo real.
    void setTitle(const char* title) {
        if (display_ && window_) {
            storeName_(display_, window_, title);
            flush_(display_);
        }
    }

    // Retorna os ângulos de rotação orbital (radianos) e distância de zoom da câmera 3D.
    float yaw() const { return yaw_; }
    float pitch() const { return pitch_; }
    float zoom() const { return zoom_; }
    bool shouldClose() const { return shouldClose_; }

    // Consome a flag de redimensionamento da janela.
    // Para que serve: avisar a Swapchain exatamente uma vez por redimensionamento.
    // Como funciona: lê `resized_`, redefine-o para false e retorna o valor lido.
    bool consumeResized() {
        const bool wasResized = resized_;
        resized_ = false;
        return wasResized;
    }

private:
    void* lib_ = nullptr;        // Handle retornado por dlopen("libX11.so.6")
    Display* display_ = nullptr; // Conexão ativa com o servidor gráfico X11
    Window window_ = 0;          // ID da janela criada no servidor X11
    Atom wmDeleteWindow_ = 0;    // Átomo do protocolo WM_DELETE_WINDOW
    uint32_t width_ = 800;       // Largura atual da área cliente em pixels
    uint32_t height_ = 600;      // Altura atual da área cliente em pixels
    bool shouldClose_ = false;   // Sinaliza término do loop principal
    bool resized_ = false;       // Sinaliza que a janela mudou de dimensões
    bool dragging_ = false;      // Indica arrasto ativo do botão esquerdo do mouse
    int lastMouseX_ = 0;         // Última posição X do mouse durante arrasto
    int lastMouseY_ = 0;         // Última posição Y do mouse durante arrasto
    float yaw_ = 0.0f;           // Rotação horizontal (eixo Y) da câmera 3D
    float pitch_ = 0.0f;         // Inclinação vertical (eixo X) da câmera 3D
    float zoom_ = 2.2f;          // Distância da câmera (zoom 3D)

    // Ponteiros de função carregados dinamicamente da libX11.so.6:
    Display* (*openDisplay_)(const char*) = nullptr; // Abre conexão com o servidor X
    int (*defaultScreen_)(Display*) = nullptr;       // Obtém índice da tela padrão
    Window (*rootWindow_)(Display*, int) = nullptr;  // Obtém janela raiz da tela
    Window (*createSimpleWindow_)(Display*, Window, int, int, unsigned int, unsigned int,
                                  unsigned int, unsigned long, unsigned long) = nullptr; // Cria janela X11
    int (*storeName_)(Display*, Window, const char*) = nullptr;            // Define título da janela
    int (*selectInput_)(Display*, Window, long) = nullptr;                 // Seleciona máscara de eventos
    Atom (*internAtom_)(Display*, const char*, Bool) = nullptr;            // Resolve átomo X11 pelo nome
    int (*setWMProtocols_)(Display*, Window, Atom*, int) = nullptr;        // Registra protocolos do WM
    int (*mapWindow_)(Display*, Window) = nullptr;                         // Torna a janela visível na tela
    int (*flush_)(Display*) = nullptr;                                     // Envia fila de comandos ao servidor X
    int (*pending_)(Display*) = nullptr;                                   // Conta eventos pendentes na fila
    int (*nextEvent_)(Display*, XEvent*) = nullptr;                        // Retira próximo evento da fila
    KeySym (*lookupKeysym_)(void*, int) = nullptr;                         // Converte keycode em KeySym
    int (*destroyWindow_)(Display*, Window) = nullptr;                     // Destrói janela no servidor X
    int (*closeDisplay_)(Display*) = nullptr;                              // Fecha conexão com o servidor X
};

} // namespace x11

// ----------------------------------------------------------------------------
// Shaders SPIR-V pré-compilados embutidos diretamente no código.
// Para que servem: definem as etapas programáveis da GPU (Vertex Shader e
//   Fragment Shader) em formato binário padronizado pela Khronos (SPIR-V),
//   eliminando a dependência do compilador externo `glslc` durante o build.
//
// Código GLSL equivalente do Vertex Shader:
//   #version 450
//   layout(location = 0) in vec2 inPos;     // Posição 2D normalizada do vértice
//   layout(location = 1) in vec4 inColor;   // Cor RGBA (a = opacidade da camada)
//   layout(location = 0) out vec4 fragColor;// Saída interpolada para o Fragment Shader
//   layout(push_constant) uniform PushConstants {
//       vec2 scale; // Fator de escala para preservar proporção 1:1 (AspectRatioRule)
//   } pc;
//   void main() {
//       gl_Position = vec4(inPos * pc.scale, 0.0, 1.0);
//       fragColor = inColor;
//   }
// ----------------------------------------------------------------------------
static const uint32_t kVertexShaderSpv[] = {
    0x07230203, 0x00010000, 0x000d000b, 0x00000027, 0x00000000, 0x00020011, 0x00000001, 0x0006000b,
    0x00000001, 0x4c534c47, 0x6474732e, 0x3035342e, 0x00000000, 0x0003000e, 0x00000000, 0x00000001,
    0x0009000f, 0x00000000, 0x00000004, 0x6e69616d, 0x00000000, 0x0000000d, 0x00000019, 0x00000023,
    0x00000025, 0x00030003, 0x00000002, 0x000001c2, 0x000a0004, 0x475f4c47, 0x4c474f4f, 0x70635f45,
    0x74735f70, 0x5f656c79, 0x656e696c, 0x7269645f, 0x69746365, 0x00006576, 0x00080004, 0x475f4c47,
    0x4c474f4f, 0x6e695f45, 0x64756c63, 0x69645f65, 0x74636572, 0x00657669, 0x00040005, 0x00000004,
    0x6e69616d, 0x00000000, 0x00060005, 0x0000000b, 0x505f6c67, 0x65567265, 0x78657472, 0x00000000,
    0x00060006, 0x0000000b, 0x00000000, 0x505f6c67, 0x7469736f, 0x006e6f69, 0x00070006, 0x0000000b,
    0x00000001, 0x505f6c67, 0x746e696f, 0x657a6953, 0x00000000, 0x00070006, 0x0000000b, 0x00000002,
    0x435f6c67, 0x4470696c, 0x61747369, 0x0065636e, 0x00070006, 0x0000000b, 0x00000003, 0x435f6c67,
    0x446c6c75, 0x61747369, 0x0065636e, 0x00030005, 0x0000000d, 0x00000000, 0x00060005, 0x00000011,
    0x68737550, 0x736e6f43, 0x746e6174, 0x00000073, 0x00040006, 0x00000011, 0x00000000, 0x0070766d,
    0x00030005, 0x00000013, 0x00006370, 0x00040005, 0x00000019, 0x6f506e69, 0x00000073, 0x00050005,
    0x00000023, 0x67617266, 0x6f6c6f43, 0x00000072, 0x00040005, 0x00000025, 0x6f436e69, 0x00726f6c,
    0x00030047, 0x0000000b, 0x00000002, 0x00050048, 0x0000000b, 0x00000000, 0x0000000b, 0x00000000,
    0x00050048, 0x0000000b, 0x00000001, 0x0000000b, 0x00000001, 0x00050048, 0x0000000b, 0x00000002,
    0x0000000b, 0x00000003, 0x00050048, 0x0000000b, 0x00000003, 0x0000000b, 0x00000004, 0x00030047,
    0x00000011, 0x00000002, 0x00040048, 0x00000011, 0x00000000, 0x00000005, 0x00050048, 0x00000011,
    0x00000000, 0x00000007, 0x00000010, 0x00050048, 0x00000011, 0x00000000, 0x00000023, 0x00000000,
    0x00040047, 0x00000019, 0x0000001e, 0x00000000, 0x00040047, 0x00000023, 0x0000001e, 0x00000000,
    0x00040047, 0x00000025, 0x0000001e, 0x00000001, 0x00020013, 0x00000002, 0x00030021, 0x00000003,
    0x00000002, 0x00030016, 0x00000006, 0x00000020, 0x00040017, 0x00000007, 0x00000006, 0x00000004,
    0x00040015, 0x00000008, 0x00000020, 0x00000000, 0x0004002b, 0x00000008, 0x00000009, 0x00000001,
    0x0004001c, 0x0000000a, 0x00000006, 0x00000009, 0x0006001e, 0x0000000b, 0x00000007, 0x00000006,
    0x0000000a, 0x0000000a, 0x00040020, 0x0000000c, 0x00000003, 0x0000000b, 0x0004003b, 0x0000000c,
    0x0000000d, 0x00000003, 0x00040015, 0x0000000e, 0x00000020, 0x00000001, 0x0004002b, 0x0000000e,
    0x0000000f, 0x00000000, 0x00040018, 0x00000010, 0x00000007, 0x00000004, 0x0003001e, 0x00000011,
    0x00000010, 0x00040020, 0x00000012, 0x00000009, 0x00000011, 0x0004003b, 0x00000012, 0x00000013,
    0x00000009, 0x00040020, 0x00000014, 0x00000009, 0x00000010, 0x00040017, 0x00000017, 0x00000006,
    0x00000003, 0x00040020, 0x00000018, 0x00000001, 0x00000017, 0x0004003b, 0x00000018, 0x00000019,
    0x00000001, 0x0004002b, 0x00000006, 0x0000001b, 0x3f800000, 0x00040020, 0x00000021, 0x00000003,
    0x00000007, 0x0004003b, 0x00000021, 0x00000023, 0x00000003, 0x00040020, 0x00000024, 0x00000001,
    0x00000007, 0x0004003b, 0x00000024, 0x00000025, 0x00000001, 0x00050036, 0x00000002, 0x00000004,
    0x00000000, 0x00000003, 0x000200f8, 0x00000005, 0x00050041, 0x00000014, 0x00000015, 0x00000013,
    0x0000000f, 0x0004003d, 0x00000010, 0x00000016, 0x00000015, 0x0004003d, 0x00000017, 0x0000001a,
    0x00000019, 0x00050051, 0x00000006, 0x0000001c, 0x0000001a, 0x00000000, 0x00050051, 0x00000006,
    0x0000001d, 0x0000001a, 0x00000001, 0x00050051, 0x00000006, 0x0000001e, 0x0000001a, 0x00000002,
    0x00070050, 0x00000007, 0x0000001f, 0x0000001c, 0x0000001d, 0x0000001e, 0x0000001b, 0x00050091,
    0x00000007, 0x00000020, 0x00000016, 0x0000001f, 0x00050041, 0x00000021, 0x00000022, 0x0000000d,
    0x0000000f, 0x0003003e, 0x00000022, 0x00000020, 0x0004003d, 0x00000007, 0x00000026, 0x00000025,
    0x0003003e, 0x00000023, 0x00000026, 0x000100fd, 0x00010038,
};

// ----------------------------------------------------------------------------
// Código GLSL equivalente do Fragment Shader:
//   #version 450
//   layout(location = 0) in vec4 fragColor; // Cor RGBA interpolada pelo rasterizador
//   layout(location = 0) out vec4 outColor; // Cor final enviada ao Color Blending
//   void main() {
//       outColor = fragColor;
//   }
// Para que serve: atribuir a cor final de cada fragmento (pixel candidato).
// Como funciona: recebe `fragColor` interpolada baricentricamente entre os
//   3 vértices do triângulo e a repassa intacta (incluindo o canal alfa `a`)
//   para o estágio de mistura em hardware (BlendRule).
// ----------------------------------------------------------------------------
static const uint32_t kFragmentShaderSpv[] = {
    0x07230203, 0x00010000, 0x00000000, 0x0000000c, 0x00000000, 0x00020011,
    0x00000001, 0x0003000e, 0x00000000, 0x00000001, 0x0007000f, 0x00000004,
    0x00000001, 0x6e69616d, 0x00000000, 0x00000008, 0x00000009, 0x00030010,
    0x00000001, 0x00000007, 0x00040047, 0x00000008, 0x0000001e, 0x00000000,
    0x00040047, 0x00000009, 0x0000001e, 0x00000000, 0x00020013, 0x00000002,
    0x00030021, 0x00000003, 0x00000002, 0x00030016, 0x00000004, 0x00000020,
    0x00040017, 0x00000005, 0x00000004, 0x00000004, 0x00040020, 0x00000006,
    0x00000001, 0x00000005, 0x00040020, 0x00000007, 0x00000003, 0x00000005,
    0x0004003b, 0x00000006, 0x00000008, 0x00000001, 0x0004003b, 0x00000007,
    0x00000009, 0x00000003, 0x00050036, 0x00000002, 0x00000001, 0x00000000,
    0x00000003, 0x000200f8, 0x0000000a, 0x0004003d, 0x00000005, 0x0000000b,
    0x00000008, 0x0003003e, 0x00000009, 0x0000000b, 0x000100fd, 0x00010038,
};

// ----------------------------------------------------------------------------
// Classe que representa um vértice 2D com cor RGBA enviado à GPU.
// Para que serve: transportar posição e cor/opacidade de cada vértice da CPU
//   para o Vertex Buffer e descrever esse formato ao pipeline Vulkan.
// Como funciona: mantém os 6 floats públicos em layout padrão contíguo
//   (24 bytes por vértice) para compatibilidade estrita com `offsetof`, e
//   fornece os descritores `getBindingDescription()` e
//   `getAttributeDescriptions()` para ligar os campos às entradas do shader.
// ----------------------------------------------------------------------------
class Vertex {
public:
    float x; // Coordenada horizontal 3D (-X = esquerda, +X = direita)
    float y; // Coordenada vertical 3D (-Y = topo, +Y = base no Vulkan)
    float z; // Coordenada de profundidade 3D
    float r; // Componente de cor Vermelho no intervalo [0, 1]
    float g; // Componente de cor Verde no intervalo [0, 1]
    float b; // Componente de cor Azul no intervalo [0, 1]
    float a; // Canal Alfa (opacidade) no intervalo [0, 1] usado pelo Alpha Blending

    // Descreve o ritmo de leitura e o passo em bytes (stride) do Vertex Buffer.
    // Para que serve: informar ao Input Assembler da GPU quantos bytes avançar
    //   a cada vértice lido do buffer vinculado no binding 0.
    // Como funciona: configura `stride = sizeof(Vertex)` (24 bytes) e
    //   `inputRate = VK_VERTEX_INPUT_RATE_VERTEX` (1 registro por vértice).
    static VkVertexInputBindingDescription getBindingDescription() {
        VkVertexInputBindingDescription binding{};
        binding.binding = 0;
        binding.stride = sizeof(Vertex);
        binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        return binding;
    }

    // Mapeia os campos da classe Vertex para as localizações do Vertex Shader.
    // Para que serve: conectar `x, y` a `location = 0` e `r, g, b, a` a `location = 1`.
    // Como funciona: calcula o deslocamento exato de cada atributo com `offsetof`
    //   e define o formato IEEE-754 de 32 bits (`R32G32_SFLOAT` e `R32G32B32A32_SFLOAT`).
    static std::array<VkVertexInputAttributeDescription, 2> getAttributeDescriptions() {
        std::array<VkVertexInputAttributeDescription, 2> attrs{};

        // Atributo 0: posição vec3 (x, y, z) em bytes [0..11]
        attrs[0].binding = 0;
        attrs[0].location = 0;
        attrs[0].format = VK_FORMAT_R32G32B32_SFLOAT;
        attrs[0].offset = static_cast<uint32_t>(offsetof(Vertex, x));

        // Atributo 1: cor vec4 (r, g, b, a) em bytes [8..23]
        attrs[1].binding = 0;
        attrs[1].location = 1;
        attrs[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attrs[1].offset = static_cast<uint32_t>(offsetof(Vertex, r));

        return attrs;
    }
};

static_assert(std::is_standard_layout<Vertex>::value,
              "Vertex precisa manter standard-layout para uso seguro de offsetof.");

// ----------------------------------------------------------------------------
// Classe que encapsula a regra de opacidade e hierarquia visual da cena.
// Para que serve: garantir formalmente que o Triângulo RGB seja sempre MAIS
//   visível do que a letra do nome ("J"), impedindo que a regra fique invertida.
// Como funciona: armazena as cores e opacidades das camadas como atributos
//   privados e impõe o invariante matemático:
//       0.0 <= letterAlpha < triangleAlpha <= 1.0
//   Na equação Porter-Duff "Over" (C_final = a_src * C_src + (1 - a_src) * C_dst):
//     1º) O triângulo RGB é desenhado com `triangleAlpha = 0.95` (alta opacidade),
//         ficando vibrante e dominante sobre o fundo escuro.
//     2º) A letra "J" é desenhada por cima com `letterAlpha = 0.20` (baixa opacidade),
//         preservando 80% da cor do triângulo por baixo e permanecendo sutil.
// ----------------------------------------------------------------------------
class OpacityVisibilityRule {
public:
    // Construtor com valores padrão validados (triângulo 0.95 > letra 0.20).
    // Para que serve: permitir configurar a regra de visibilidade mantendo o
    //   contrato inviolável de que o triângulo domina a letra.
    // Como funciona: delega para `setOpacities()` para validar os limites [0, 1]
    //   e verificar `triangleAlpha > letterAlpha`.
    explicit OpacityVisibilityRule(
        float triangleAlpha = 0.95f,
        float letterAlpha = 0.20f,
        std::array<float, 4> clearColor = {0.03f, 0.04f, 0.08f, 1.0f},
        std::array<float, 3> letterRgb = {1.00f, 0.98f, 0.92f})
        : clearColor_(clearColor),
          letterRgb_(letterRgb) {
        setOpacities(triangleAlpha, letterAlpha);
    }

    // Atualiza e valida os fatores de opacidade do triângulo e da letra.
    // Para que serve: impedir em tempo de execução qualquer inversão da regra
    //   de visibilidade entre o triângulo e a letra.
    // Como funciona: rejeita valores fora de [0.0, 1.0] ou situações em que
    //   `triangleAlpha <= letterAlpha`, lançando `std::invalid_argument`.
    void setOpacities(float triangleAlpha, float letterAlpha) {
        if (triangleAlpha < 0.0f || triangleAlpha > 1.0f ||
            letterAlpha < 0.0f || letterAlpha > 1.0f) {
            throw std::invalid_argument(
                "Regra de opacidade inválida: valores alfa devem estar em [0.0, 1.0].");
        }
        if (triangleAlpha <= letterAlpha) {
            throw std::invalid_argument(
                "Regra de visibilidade violada: o triângulo precisa ter opacidade "
                "estritamente maior que a da letra do nome.");
        }
        triangleAlpha_ = triangleAlpha;
        letterAlpha_ = letterAlpha;
    }

    // Calcula a cor resultante teórica pela equação Porter-Duff Over (C_src sobre C_dst).
    // Para que serve: documentar e verificar numericamente o peso visual de cada
    //   camada na composição final.
    // Como funciona: aplica `a_src * C_src + (1 - a_src) * C_dst` canal a canal.
    static std::array<float, 3> evaluatePorterDuffOver(const std::array<float, 3>& dstRgb,
                                                       const std::array<float, 3>& srcRgb,
                                                       float srcAlpha) {
        return {
            srcAlpha * srcRgb[0] + (1.0f - srcAlpha) * dstRgb[0],
            srcAlpha * srcRgb[1] + (1.0f - srcAlpha) * dstRgb[1],
            srcAlpha * srcRgb[2] + (1.0f - srcAlpha) * dstRgb[2],
        };
    }

    // Retorna a cor de limpeza (fundo escuro) aplicada no início do RenderPass.
    const std::array<float, 4>& clearColor() const { return clearColor_; }

    // Retorna a opacidade alta do triângulo RGB (padrão 0.95).
    float triangleAlpha() const { return triangleAlpha_; }

    // Retorna a opacidade baixa da letra "J" (padrão 0.20).
    float letterAlpha() const { return letterAlpha_; }

    // Retorna a razão de dominância entre a opacidade do triângulo e a da letra.
    // Para que serve: quantificar o quanto o triângulo é mais opaco que a letra.
    // Como funciona: divide `triangleAlpha_` por `letterAlpha_` (ex.: 0.95 / 0.20 = 4.75x).
    float dominanceRatio() const {
        return (letterAlpha_ > 0.0f) ? (triangleAlpha_ / letterAlpha_) : std::numeric_limits<float>::infinity();
    }

    // Retorna o componente vermelho da cor base da letra "J".
    float letterR() const { return letterRgb_[0]; }

    // Retorna o componente verde da cor base da letra "J".
    float letterG() const { return letterRgb_[1]; }

    // Retorna o componente azul da cor base da letra "J".
    float letterB() const { return letterRgb_[2]; }

private:
    std::array<float, 4> clearColor_; // Cor RGBA do fundo azul-escuro da cena
    std::array<float, 3> letterRgb_;  // Cor RGB branco-marfim suave da letra "J"
    float triangleAlpha_ = 0.85f;     // Opacidade ajustada para oclusão (85%)
    float letterAlpha_ = 0.50f;       // Opacidade aumentada das letras (50%) para visualizar oclusão
};

// ----------------------------------------------------------------------------
// Classe que encapsula a regra de preservação da proporção (Aspect Ratio).
// Para que serve: evitar que o triângulo e a letra "J" fiquem esticados ou
//   achatados quando a janela tiver largura diferente da altura.
// Como funciona: calcula um par `(scaleX, scaleY)` enviado via Push Constants ao
//   Vertex Shader, comprimindo o eixo maior na razão do eixo menor para manter
//   escala isotrópica 1:1 no espaço normalizado (NDC).
// ----------------------------------------------------------------------------
class AspectRatioRule {
public:
    // Constrói o fator de escala a partir das dimensões atuais da imagem da Swapchain.
    // Para que serve: encapsular a matemática de correção de aspecto por quadro.
    // Como funciona: protege contra dimensões nulas usando `std::max(1u, ...)` e
    //   calcula `h/w` em X se a janela for larga, ou `w/h` em Y se for alta.
    explicit AspectRatioRule(VkExtent2D extent) {
        const float w = static_cast<float>(std::max(1u, extent.width));
        const float h = static_cast<float>(std::max(1u, extent.height));
        scale_[0] = (w >= h) ? (h / w) : 1.0f;
        scale_[1] = (w >= h) ? 1.0f : (w / h);
        aspect_ = w / h;
    }

    // Constrói matriz Model-View-Projection (column-major, 16 floats = 64 bytes)
    // aplicando rotação 3D orbital (yaw, pitch), zoom e projeção perspectiva Vulkan.
    std::array<float, 16> buildMvp(float yaw, float pitch, float zoom) const {
        const float cy = std::cos(yaw), sy = std::sin(yaw);
        const float cp = std::cos(pitch), sp = std::sin(pitch);

        // Rotação orbital: R_x(pitch) * R_y(yaw)
        const float r00 = cy,       r01 = 0.0f, r02 = sy;
        const float r10 = sp * sy,  r11 = cp,   r12 = -sp * cy;
        const float r20 = -cp * sy, r21 = sp,   r22 = cp * cy;

        // Projeção perspectiva simples compatível com NDC Vulkan (Z em [0, 1])
        const float f = 1.0f / std::tan(0.78539816f * 0.5f); // FOV 45 deg
        const float nearZ = 0.1f;
        const float farZ = 50.0f;
        const float px = f / aspect_;
        const float py = f;
        const float pz = farZ / (nearZ - farZ);
        const float pw = (nearZ * farZ) / (nearZ - farZ);

        // View: câmera em (0, 0, -zoom) olhando para a origem (Z+ para dentro da tela)
        // P * T(0, 0, -zoom) * R
        std::array<float, 16> m{};
        m[0]  = px * r00; m[1]  = py * r10; m[2]  = -pz * r20; m[3]  = r20;
        m[4]  = px * r01; m[5]  = py * r11; m[6]  = -pz * r21; m[7]  = r21;
        m[8]  = px * r02; m[9]  = py * r12; m[10] = -pz * r22; m[11] = r22;
        m[12] = 0.0f;     m[13] = 0.0f;     m[14] = pz * (-zoom) + pw; m[15] = zoom;
        return m;
    }

    // Retorna ponteiro para o vetor `float[2]` (compatibilidade).
    const float* data() const { return scale_.data(); }

    // Retorna o tamanho em bytes da matriz MVP (64 bytes) enviada via Push Constants.
    static constexpr uint32_t sizeBytes() { return 16u * static_cast<uint32_t>(sizeof(float)); }

private:
    std::array<float, 2> scale_{1.0f, 1.0f}; // Fatores multiplicativos (scaleX, scaleY)
    float aspect_ = 4.0f / 3.0f;
};

// ----------------------------------------------------------------------------
// Classe que encapsula a regra de Alpha Blending em hardware da GPU.
// Para que serve: configurar o estágio Color Blending do Graphics Pipeline para
//   combinar fragmentos translúcidos sobre o conteúdo já presente no framebuffer.
// Como funciona: gera a estrutura `VkPipelineColorBlendAttachmentState` com a
//   equação Porter-Duff "Over" para canais RGB:
//     RGB_final = (alpha_src * RGB_src) + ((1 - alpha_src) * RGB_dst)
//   mantendo o canal alfa de destino preservado (`0 * A_src + 1 * A_dst`).
// ----------------------------------------------------------------------------
class BlendRule {
public:
    // Constrói a configuração Vulkan de mistura de cores para o anexo do framebuffer.
    // Para que serve: isolar os fatores e operações de blending em um objeto reutilizável.
    // Como funciona: preenche `VkPipelineColorBlendAttachmentState` com
    //   `SRC_ALPHA`, `ONE_MINUS_SRC_ALPHA` e `VK_BLEND_OP_ADD`.
    static VkPipelineColorBlendAttachmentState createAlphaOverAttachment() {
        VkPipelineColorBlendAttachmentState attachment{};
        attachment.blendEnable = VK_TRUE;
        attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        attachment.colorBlendOp = VK_BLEND_OP_ADD;
        attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ZERO;
        attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        attachment.alphaBlendOp = VK_BLEND_OP_ADD;
        attachment.colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
            VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        return attachment;
    }
};

// ----------------------------------------------------------------------------
// Classe base abstrata para qualquer regra de construção geométrica 2D.
// Para que serve: definir um contrato polimórfico único para todas as formas
//   renderizáveis da cena, permitindo compor camadas de maneira extensível.
// Como funciona: cada classe derivada implementa `buildVertices()`, `name()` e
//   `opacity()`, reutilizando os métodos protegidos `appendTriangle()` e
//   `appendQuad()` para gerar triângulos no padrão `VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST`.
// ----------------------------------------------------------------------------
class RenderableShape {
public:
    // Destrutor virtual necessário para exclusão polimórfica via ponteiro base.
    virtual ~RenderableShape() = default;

    // Gera e anexa os vértices desta forma ao vetor de saída `out`.
    virtual void buildVertices(std::vector<Vertex>& out) const = 0;

    // Retorna o nome descritivo da camada geométrica.
    virtual const char* name() const = 0;

    // Retorna a opacidade [0..1] associada a esta forma para validação de camada.
    virtual float opacity() const = 0;

protected:
    // Adiciona um triângulo definido por 3 vértices completos ao buffer de saída.
    // Para que serve: primitiva elementar emitida para a topologia TRIANGLE_LIST.
    // Como funciona: insere v0, v1 e v2 sequencialmente no vetor `out`.
    static void appendTriangle(std::vector<Vertex>& out,
                               const Vertex& v0,
                               const Vertex& v1,
                               const Vertex& v2) {
        out.push_back(v0);
        out.push_back(v1);
        out.push_back(v2);
    }

    // Decompõe um retângulo alinhado aos eixos [x0..x1] x [y0..y1] em 2 triângulos.
    // Para que serve: construir barras retangulares na GPU, já que o rasterizador
    //   opera sobre triângulos e não sobre quadriláteros nativos.
    // Como funciona: define os 4 cantos do retângulo com a mesma cor RGBA e
    //   divide pela diagonal (x0,y0)-(x1,y1), emitindo 6 vértices (2 triângulos).
    static void appendQuad(std::vector<Vertex>& out,
                           float x0, float y0,
                           float x1, float y1,
                           float r, float g, float b, float a) {
        const Vertex topLeft{x0, y0, r, g, b, a};
        const Vertex topRight{x1, y0, r, g, b, a};
        const Vertex bottomRight{x1, y1, r, g, b, a};
        const Vertex bottomLeft{x0, y1, r, g, b, a};

        appendTriangle(out, topLeft, topRight, bottomRight);
        appendTriangle(out, topLeft, bottomRight, bottomLeft);
    }
};

// ----------------------------------------------------------------------------
// Classe com a regra de construção do Triângulo RGB interpolado.
// Para que serve: encapsular as coordenadas canônicas do triângulo, as cores
//   primárias aditivas nos vértices e a regra de alta opacidade da cena.
// Como funciona: lê `rule.triangleAlpha()` (0.95 por padrão) e constrói um
//   triângulo equilátero aproximado com topo Vermelho (R), base direita Verde (G)
//   e base esquerda Azul (B). Durante a rasterização na GPU, o hardware interpola
//   essas cores por coordenadas baricêntricas em cada pixel interno.
// ----------------------------------------------------------------------------
class RgbTriangleShape final : public RenderableShape {
public:
    // Constrói a forma do triângulo vinculada à regra de visibilidade vigente.
    // Para que serve: garantir que o triângulo receba sempre a alta opacidade
    //   definida em `OpacityVisibilityRule`.
    // Como funciona: copia `rule.triangleAlpha()` para o membro privado `alpha_`.
    explicit RgbTriangleShape(const OpacityVisibilityRule& rule)
        : alpha_(rule.triangleAlpha()) {}

    // Identifica a camada como o triângulo RGB dominante da cena.
    const char* name() const override { return "Triângulo RGB Dominante"; }

    // Informa a opacidade aplicada aos 3 vértices do triângulo.
    float opacity() const override { return alpha_; }

    // Emite os 3 vértices RGB com alta opacidade para o Vertex Buffer.
    // Para que serve: construir a geometria principal da cena.
    // Como funciona: chama `appendTriangle()` com Vermelho no topo (0.00, -0.68),
    //   Verde à direita (0.75, 0.62) e Azul à esquerda (-0.75, 0.62).
    void buildVertices(std::vector<Vertex>& out) const override {
        // Corpo translúcido da lente NPR (vidro estilizado em tons ciano/azul)
        const float lensAlpha = 0.35f;
        appendTriangle(
            out,
            Vertex{ 0.00f, -0.68f, 0.0f, 0.35f, 0.85f, 1.00f, lensAlpha},
            Vertex{ 0.75f,  0.62f, 0.0f, 0.10f, 0.55f, 0.85f, lensAlpha},
            Vertex{-0.75f,  0.62f, 0.0f, 0.15f, 0.65f, 0.90f, lensAlpha}
        );

        // Reflexo especular estilizado (faixa cel-shaded de brilho na lente)
        appendTriangle(
            out,
            Vertex{-0.18f, -0.35f, -0.001f, 0.90f, 0.98f, 1.00f, 0.45f},
            Vertex{ 0.05f, -0.58f, -0.001f, 0.90f, 0.98f, 1.00f, 0.45f},
            Vertex{-0.45f,  0.12f, -0.001f, 0.75f, 0.95f, 1.00f, 0.25f}
        );

        // Contorno NPR (borda estilizada da lente) ao redor das 3 arestas
        const std::array<std::array<float, 2>, 3> tri = {{
            {{ 0.00f, -0.68f}},
            {{ 0.75f,  0.62f}},
            {{-0.75f,  0.62f}}
        }};
        constexpr float kRimThickness = 0.032f;
        for (size_t i = 0; i < 3; ++i) {
            const auto& p0 = tri[i];
            const auto& p1 = tri[(i + 1) % 3];
            const float dx = p1[0] - p0[0];
            const float dy = p1[1] - p0[1];
            const float len = std::sqrt(dx * dx + dy * dy);
            const float nx = (dy / len) * kRimThickness;
            const float ny = (-dx / len) * kRimThickness;
            const Vertex v0{p0[0],      p0[1],      -0.002f, 0.85f, 0.97f, 1.00f, 0.95f};
            const Vertex v1{p1[0],      p1[1],      -0.002f, 0.85f, 0.97f, 1.00f, 0.95f};
            const Vertex v2{p1[0] + nx, p1[1] + ny, -0.002f, 0.20f, 0.75f, 0.95f, 0.95f};
            const Vertex v3{p0[0] + nx, p0[1] + ny, -0.002f, 0.20f, 0.75f, 0.95f, 0.95f};
            appendTriangle(out, v0, v1, v2);
            appendTriangle(out, v0, v2, v3);
        }
    }

private:
    float alpha_; // Opacidade alta do triângulo (0.95), tornando-o o elemento mais visível
};

// ----------------------------------------------------------------------------
// [VERIFICAÇÃO NURBS] Avaliador e tesselador adaptativo de curvas NURBS (Splines).
// Para que serve: representar curvas suaves (letras J e V) por pontos de controle,
//   pesos racionais e vetor de nós (knot vector), gerando malha triangular com
//   subdivisão adaptativa baseada no erro de planicidade (flatness tolerance).
// Como funciona:
//   1. `evaluate(u)` aplica a recorrência de Cox-de Boor racional:
//      C(u) = sum(N_{i,p}(u) * w_i * P_i) / sum(N_{i,p}(u) * w_i).
//   2. `tessellateAdaptive()` subdivide recursivamente [u0, u1] apenas quando a
//      distância do ponto médio C((u0+u1)/2) ao segmento C(u0)-C(u1) excede
//      `tolerance` (até `maxDepth`), concentrando vértices nas regiões curvas e
//      economizando triângulos nos trechos quase retos.
//   3. `appendAdaptiveRibbon()` extruda a polilinha adaptativa em uma fita 2D/3D
//      de triângulos com espessura `halfWidth` para renderização no Vulkan.
// ----------------------------------------------------------------------------
class NurbsCurve3D {
public:
    static inline float viewTolerance_ = 0.002f;

    // Atualiza a tolerância de subdivisão adaptativa conforme o zoom da câmera (View-Adaptive Rendering).
    static void setViewTolerance(float zoom) {
        viewTolerance_ = std::clamp(0.0009f * zoom, 0.0003f, 0.015f);
    }

    static float viewTolerance() { return viewTolerance_; }

    struct ControlPoint {
        float x, y, z;
        float weight;
    };

    static float basisCoxDeBoor(int i, int p, float u, const std::vector<float>& knots) {
        if (p == 0) {
            return (u >= knots[i] && u < knots[i + 1]) ? 1.0f : 0.0f;
        }
        float left = 0.0f;
        const float denomLeft = knots[i + p] - knots[i];
        if (denomLeft > 1e-6f) {
            left = ((u - knots[i]) / denomLeft) * basisCoxDeBoor(i, p - 1, u, knots);
        }
        float right = 0.0f;
        const float denomRight = knots[i + p + 1] - knots[i + 1];
        if (denomRight > 1e-6f) {
            right = ((knots[i + p + 1] - u) / denomRight) * basisCoxDeBoor(i + 1, p - 1, u, knots);
        }
        return left + right;
    }

    static std::array<float, 3> evaluate(const std::vector<ControlPoint>& cps,
                                         const std::vector<float>& knots,
                                         int degree,
                                         float u) {
        const int n = static_cast<int>(cps.size()) - 1;
        const float uMax = knots[n + 1];
        if (u >= uMax) {
            return {cps.back().x, cps.back().y, cps.back().z};
        }
        float sumW = 0.0f;
        float sx = 0.0f, sy = 0.0f, sz = 0.0f;
        for (int i = 0; i <= n; ++i) {
            const float b = basisCoxDeBoor(i, degree, u, knots) * cps[i].weight;
            sx += b * cps[i].x;
            sy += b * cps[i].y;
            sz += b * cps[i].z;
            sumW += b;
        }
        if (sumW < 1e-6f) {
            return {cps.back().x, cps.back().y, cps.back().z};
        }
        return {sx / sumW, sy / sumW, sz / sumW};
    }

    static void subdivideAdaptive(const std::vector<ControlPoint>& cps,
                                  const std::vector<float>& knots,
                                  int degree,
                                  float u0, const std::array<float, 3>& p0,
                                  float u1, const std::array<float, 3>& p1,
                                  float tolerance,
                                  int depth,
                                  int maxDepth,
                                  std::vector<std::array<float, 3>>& outPts) {
        const float um = 0.5f * (u0 + u1);
        const auto pm = evaluate(cps, knots, degree, um);
        const float mx = 0.5f * (p0[0] + p1[0]);
        const float my = 0.5f * (p0[1] + p1[1]);
        const float mz = 0.5f * (p0[2] + p1[2]);
        const float dx = pm[0] - mx;
        const float dy = pm[1] - my;
        const float dz = pm[2] - mz;
        const float err = std::sqrt(dx * dx + dy * dy + dz * dz);

        if (depth < maxDepth && err > tolerance) {
            subdivideAdaptive(cps, knots, degree, u0, p0, um, pm, tolerance, depth + 1, maxDepth, outPts);
            subdivideAdaptive(cps, knots, degree, um, pm, u1, p1, tolerance, depth + 1, maxDepth, outPts);
        } else {
            outPts.push_back(p1);
        }
    }

    static std::vector<std::array<float, 3>> tessellateAdaptive(const std::vector<ControlPoint>& cps,
                                                                const std::vector<float>& knots,
                                                                int degree,
                                                                float tolerance = 0.0025f,
                                                                int maxDepth = 7) {
        const float u0 = knots[degree];
        const float u1 = knots[cps.size()];
        const auto p0 = evaluate(cps, knots, degree, u0);
        const auto p1 = evaluate(cps, knots, degree, u1);
        std::vector<std::array<float, 3>> pts;
        pts.push_back(p0);
        subdivideAdaptive(cps, knots, degree, u0, p0, u1, p1, tolerance, 0, maxDepth, pts);
        return pts;
    }

    static void appendAdaptiveRibbon(std::vector<Vertex>& out,
                                     const std::vector<std::array<float, 3>>& pts,
                                     float halfWidth,
                                     float r, float g, float b, float a,
                                     const std::function<void(std::vector<Vertex>&, const Vertex&, const Vertex&, const Vertex&)>& emitTri) {
        if (pts.size() < 2) return;
        for (size_t i = 0; i + 1 < pts.size(); ++i) {
            const auto& p0 = pts[i];
            const auto& p1 = pts[i + 1];
            const float dx = p1[0] - p0[0];
            const float dy = p1[1] - p0[1];
            const float len = std::sqrt(dx * dx + dy * dy);
            if (len < 1e-6f) continue;
            const float nx = (-dy / len) * halfWidth;
            const float ny = ( dx / len) * halfWidth;

            const Vertex a0{p0[0] + nx, p0[1] + ny, p0[2], r, g, b, a};
            const Vertex b0{p0[0] - nx, p0[1] - ny, p0[2], r, g, b, a};
            const Vertex a1{p1[0] + nx, p1[1] + ny, p1[2], r, g, b, a};
            const Vertex b1{p1[0] - nx, p1[1] - ny, p1[2], r, g, b, a};

            emitTri(out, a0, b0, a1);
            emitTri(out, b0, b1, a1);
        }
    }
};

// ----------------------------------------------------------------------------
// Classe com a regra de construção geométrica da letra "J" (inicial de Javier).
// Para que serve: modelar a letra "J" por composição analítica de primitivas
//   2D (barras retangulares + arco semicircular discretizado em triângulos) e
//   aplicar a baixa opacidade determinada por `OpacityVisibilityRule`.
// Como funciona: centraliza todos os parâmetros dimensionais na struct privada
//   `GeometrySpec` e decompõe a letra em 4 partes ordenadas: barra superior,
//   haste vertical, arco inferior em "U" (24 segmentos) e ponta esquerda.
// ----------------------------------------------------------------------------
class LetterJShape final : public RenderableShape {
public:
    // Constrói a forma da letra "J" aplicando cor e baixa opacidade da regra.
    // Para que serve: assegurar que a letra seja desenhada como marca sutil e
    //   translúcida sobre o triângulo, nunca mais opaca que ele.
    // Como funciona: extrai RGB e `letterAlpha()` de `OpacityVisibilityRule`.
    explicit LetterJShape(const OpacityVisibilityRule& rule)
        : r_(rule.letterR()),
          g_(rule.letterG()),
          b_(rule.letterB()),
          alpha_(rule.letterAlpha()) {}

    // Identifica a camada como a letra "J" translúcida.
    const char* name() const override { return "Letra J Translúcida"; }

    // Informa a baixa opacidade aplicada a todos os vértices da letra.
    float opacity() const override { return alpha_; }

    // [VERIFICAÇÃO NURBS - LETRA J]
    // Constrói a letra "J" como curva NURBS adaptativa (barra superior + haste + gancho).
    void buildVertices(std::vector<Vertex>& out) const override {
        auto emitTri = [](std::vector<Vertex>& dst, const Vertex& v0, const Vertex& v1, const Vertex& v2) {
            appendTriangle(dst, v0, v1, v2);
        };
        const float halfW = 0.010f; // Linhas finas para a letra J

        // Barra superior do "J" (spline linear/quadrática à esquerda em x = [-0.30, -0.08], z = 0.15f atrás do triângulo)
        const std::vector<NurbsCurve3D::ControlPoint> topBarCps = {
            {-0.30f, -0.26f, 0.15f, 1.0f},
            {-0.19f, -0.26f, 0.15f, 1.0f},
            {-0.08f, -0.26f, 0.15f, 1.0f},
        };
        const std::vector<float> topBarKnots = {0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f};
        const auto topPts = NurbsCurve3D::tessellateAdaptive(topBarCps, topBarKnots, 2, NurbsCurve3D::viewTolerance(), 6);
        NurbsCurve3D::appendAdaptiveRibbon(out, topPts, halfW, r_, g_, b_, alpha_, emitTri);

        // Haste vertical + gancho curvo em "U" do "J" via NURBS cúbica racional (z = 0.15f atrás do triângulo)
        const std::vector<NurbsCurve3D::ControlPoint> hookCps = {
            {-0.16f, -0.26f, 0.15f, 1.0f},
            {-0.16f,  0.00f, 0.15f, 1.0f},
            {-0.16f,  0.26f, 0.15f, 1.0f},
            {-0.26f,  0.34f, 0.15f, 1.4f}, // Peso > 1 acentua a curvatura do gancho
            {-0.36f,  0.26f, 0.15f, 1.0f},
            {-0.36f,  0.14f, 0.15f, 1.0f},
        };
        const std::vector<float> hookKnots = {0.0f, 0.0f, 0.0f, 0.0f, 0.33f, 0.66f, 1.0f, 1.0f, 1.0f, 1.0f};
        const auto hookPts = NurbsCurve3D::tessellateAdaptive(hookCps, hookKnots, 3, NurbsCurve3D::viewTolerance(), 7);
        NurbsCurve3D::appendAdaptiveRibbon(out, hookPts, halfW, r_, g_, b_, alpha_, emitTri);
    }

private:
    // Especificação paramétrica da geometria da letra "J" em coordenadas normalizadas.
    // Para que serve: documentar e concentrar as dimensões exatas de cada traço.
    struct GeometrySpec {
        static constexpr float kTopBarX0 = -0.06f;      // Limite esquerdo da barra superior
        static constexpr float kTopBarY0 = -0.28f;      // Borda superior da barra superior
        static constexpr float kTopBarX1 =  0.20f;      // Limite direito da barra superior
        static constexpr float kTopBarY1 = -0.20f;      // Borda inferior da barra superior

        static constexpr float kStemX0 = 0.05f;         // Limite esquerdo da haste vertical
        static constexpr float kStemY0 = -0.20f;        // Topo da haste (conecta à barra)
        static constexpr float kStemX1 = 0.14f;         // Limite direito da haste vertical
        static constexpr float kStemY1 =  0.24f;        // Base da haste (início do arco)

        static constexpr float kArcCenterX = -0.055f;   // Centro X do semicírculo inferior
        static constexpr float kArcCenterY =  0.24f;    // Centro Y do semicírculo inferior
        static constexpr float kArcInnerR = 0.105f;     // Raio interno da curva em "U"
        static constexpr float kArcOuterR = 0.195f;     // Raio externo da curva em "U"
        static constexpr int kArcSegments = 24;         // Quantidade de fatias angulares do arco
        static constexpr float kPi = 3.14159265358979323846f; // Constante pi em precisão float

        static constexpr float kTipX0 = -0.25f;         // Limite esquerdo da ponta do gancho
        static constexpr float kTipY0 =  0.18f;         // Topo da ponta esquerda do gancho
        static constexpr float kTipX1 = -0.16f;         // Limite direito da ponta do gancho
        static constexpr float kTipY1 =  0.24f;         // Base da ponta (encontra o arco em pi)
    };

    float r_;     // Componente vermelho da letra "J"
    float g_;     // Componente verde da letra "J"
    float b_;     // Componente azul da letra "J"
    float alpha_; // Baixa opacidade (0.20) para manter o triângulo dominante

    // Constrói a barra horizontal superior da letra "J".
    // Para que serve: formar a serifa/topo característico da letra "J".
    // Como funciona: emite 1 quadrilátero (2 triângulos) via `appendQuad()`.
    void buildTopBar(std::vector<Vertex>& out) const {
        appendQuad(out,
                   GeometrySpec::kTopBarX0, GeometrySpec::kTopBarY0,
                   GeometrySpec::kTopBarX1, GeometrySpec::kTopBarY1,
                   r_, g_, b_, alpha_);
    }

    // Constrói a haste vertical direita ligando a barra superior ao gancho.
    // Para que serve: formar o corpo vertical principal da letra "J".
    // Como funciona: emite 1 quadrilátero (2 triângulos) contínuo abaixo da barra.
    void buildVerticalStem(std::vector<Vertex>& out) const {
        appendQuad(out,
                   GeometrySpec::kStemX0, GeometrySpec::kStemY0,
                   GeometrySpec::kStemX1, GeometrySpec::kStemY1,
                   r_, g_, b_, alpha_);
    }

    // Constrói a curva inferior em forma de "U" por discretização angular.
    // Para que serve: suavizar o gancho da letra "J" usando apenas triângulos.
    // Como funciona: divide o intervalo angular [0, pi] em 24 fatias; em cada
    //   fatia [a0, a1], projeta pontos nos raios interno e externo com cos/sin
    //   e gera 2 triângulos formando um trapézio do anel circular.
    void buildHookArc(std::vector<Vertex>& out) const {
        for (int i = 0; i < GeometrySpec::kArcSegments; ++i) {
            const float a0 = GeometrySpec::kPi * static_cast<float>(i) /
                             static_cast<float>(GeometrySpec::kArcSegments);
            const float a1 = GeometrySpec::kPi * static_cast<float>(i + 1) /
                             static_cast<float>(GeometrySpec::kArcSegments);

            const float c0 = std::cos(a0);
            const float s0 = std::sin(a0);
            const float c1 = std::cos(a1);
            const float s1 = std::sin(a1);

            const Vertex inner0{
                GeometrySpec::kArcCenterX + GeometrySpec::kArcInnerR * c0,
                GeometrySpec::kArcCenterY + GeometrySpec::kArcInnerR * s0,
                r_, g_, b_, alpha_
            };
            const Vertex outer0{
                GeometrySpec::kArcCenterX + GeometrySpec::kArcOuterR * c0,
                GeometrySpec::kArcCenterY + GeometrySpec::kArcOuterR * s0,
                r_, g_, b_, alpha_
            };
            const Vertex inner1{
                GeometrySpec::kArcCenterX + GeometrySpec::kArcInnerR * c1,
                GeometrySpec::kArcCenterY + GeometrySpec::kArcInnerR * s1,
                r_, g_, b_, alpha_
            };
            const Vertex outer1{
                GeometrySpec::kArcCenterX + GeometrySpec::kArcOuterR * c1,
                GeometrySpec::kArcCenterY + GeometrySpec::kArcOuterR * s1,
                r_, g_, b_, alpha_
            };

            appendTriangle(out, inner0, outer0, outer1);
            appendTriangle(out, inner0, outer1, inner1);
        }
    }

    // Constrói a ponta vertical esquerda de acabamento do gancho da letra "J".
    // Para que serve: fechar a extremidade esquerda da curva em "U".
    // Como funciona: posiciona um pequeno retângulo conectado ao término do arco.
    void buildLeftTip(std::vector<Vertex>& out) const {
        appendQuad(out,
                   GeometrySpec::kTipX0, GeometrySpec::kTipY0,
                   GeometrySpec::kTipX1, GeometrySpec::kTipY1,
                   r_, g_, b_, alpha_);
    }
};

// ----------------------------------------------------------------------------
// Classe compositora da cena em camadas ordenadas (Algoritmo do Pintor).
// Para que serve: organizar a ordem exata de desenho das primitivas 2D na GPU,
//   assegurando que a regra de opacidade produza o resultado visual correto.
// Como funciona: em composição por Alpha Blending sem Z-buffer, a ordem de
//   emissão dos vértices determina quem fica atrás (C_dst) e quem fica na
//   frente (C_src). `createDefaultScene()` adiciona:
//     1º) RgbTriangleShape (alta opacidade = 0.95) -> base dominante e nítida
//     2º) LetterJShape (baixa opacidade = 0.20)    -> camada translúcida sutil
//   Além disso, valida que a camada base possui maior opacidade que as camadas
//   sobrepostas, garantindo que o triângulo seja sempre o mais visível.
// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------
// [VERIFICAÇÃO NURBS - LETRA V]
// Classe com a regra de construção geométrica da letra "V" ao lado da letra "J".
// Para que serve: modelar a letra "V" usando curvas NURBS com subdivisão
//   adaptativa (`NurbsCurve3D::tessellateAdaptive`) e mesma baixa opacidade.
// Como funciona: define pontos de controle para as duas hastes diagonais da
//   letra "V" (x em [+0.06, +0.34]) com peso racional no vértice inferior.
// ----------------------------------------------------------------------------
class LetterVShape final : public RenderableShape {
public:
    explicit LetterVShape(const OpacityVisibilityRule& rule)
        : r_(rule.letterR()),
          g_(rule.letterG()),
          b_(rule.letterB()),
          alpha_(rule.letterAlpha()) {}

    const char* name() const override { return "Letra V Translúcida (NURBS)"; }
    float opacity() const override { return alpha_; }

    void buildVertices(std::vector<Vertex>& out) const override {
        auto emitTri = [](std::vector<Vertex>& dst, const Vertex& v0, const Vertex& v1, const Vertex& v2) {
            appendTriangle(dst, v0, v1, v2);
        };
        const float halfW = 0.008f; // Linhas finas sem superfície preenchida para a letra V

        // Curva NURBS normal da letra "V" (z = 0.15f atrás do triângulo)
        const std::vector<NurbsCurve3D::ControlPoint> vCps = {
            {0.06f, -0.26f, 0.15f, 1.0f},
            {0.13f,  0.02f, 0.15f, 1.0f},
            {0.20f,  0.30f, 0.15f, 2.5f},
            {0.27f,  0.02f, 0.15f, 1.0f},
            {0.34f, -0.26f, 0.15f, 1.0f},
        };
        const std::vector<float> vKnots = {0.0f, 0.0f, 0.0f, 0.35f, 0.65f, 1.0f, 1.0f, 1.0f};
        const auto vPts = NurbsCurve3D::tessellateAdaptive(vCps, vKnots, 2, NurbsCurve3D::viewTolerance(), 7);
        NurbsCurve3D::appendAdaptiveRibbon(out, vPts, halfW, r_, g_, b_, alpha_, emitTri);
    }

private:
    float r_;
    float g_;
    float b_;
    float alpha_;
};

class SceneComposer {
public:
    // Adiciona uma nova camada geométrica ao final da sequência de renderização.
    // Para que serve: empilhar formas da mais distante (fundo) para a mais próxima.
    // Como funciona: transfere a posse do ponteiro `std::unique_ptr<RenderableShape>`.
    void addLayer(std::unique_ptr<RenderableShape> shape) {
        if (!shape) {
            throw std::invalid_argument("Camada nula não pode ser adicionada à cena.");
        }
        layers_.push_back(std::move(shape));
    }

    // Gera e concatena todos os vértices das camadas na ordem registrada.
    // Para que serve: produzir um único buffer linear consumido por `vkCmdDraw()`.
    // Como funciona: pré-reserva espaço no vetor e invoca `buildVertices()` em
    //   cada camada na ordem exata de inserção (Algoritmo do Pintor).
    std::vector<Vertex> buildAllVertices() const {
        std::vector<Vertex> vertices;
        vertices.reserve(256);
        for (const auto& layer : layers_) {
            layer->buildVertices(vertices);
        }
        return vertices;
    }

    // Retorna o resumo textual das camadas registradas e suas opacidades.
    // Para que serve: permitir inspeção/log da hierarquia visual no terminal.
    void printLayerSummary(std::ostream& os, const OpacityVisibilityRule& rule) const {
        os << "Composição da cena (Algoritmo do Pintor, razão de dominância "
           << rule.dominanceRatio() << "x):\n";
        for (size_t i = 0; i < layers_.size(); ++i) {
            os << "  Camada " << (i + 1) << ": " << layers_[i]->name()
               << " | opacidade alpha = " << layers_[i]->opacity() << '\n';
        }
    }

    // Constrói a cena padrão obedecendo estritamente às regras de visibilidade.
    // Para que serve: centralizar a montagem oficial (Triângulo RGB + Letra J).
    // Como funciona: instancia primeiro `RgbTriangleShape(rule)` e depois
    //   `LetterJShape(rule)`, validando que a primeira camada é mais opaca que
    //   a segunda antes de retornar o compositor.
    static SceneComposer createDefaultScene(const OpacityVisibilityRule& rule) {
        SceneComposer composer;
        auto triangle = std::make_unique<RgbTriangleShape>(rule);
        auto letterJ = std::make_unique<LetterJShape>(rule);
        auto letterV = std::make_unique<LetterVShape>(rule);

        if (triangle->opacity() <= letterJ->opacity() || triangle->opacity() <= letterV->opacity()) {
            throw std::logic_error(
                "Inconsistência de composição: o triângulo precisa ser mais opaco que as letras.");
        }

        composer.addLayer(std::move(letterJ));
        composer.addLayer(std::move(letterV));
        composer.addLayer(std::move(triangle));
        return composer;
    }

private:
    std::vector<std::unique_ptr<RenderableShape>> layers_; // Lista ordenada de camadas 2D
};

// ----------------------------------------------------------------------------
// Utilitário de verificação de erros da API Vulkan.
// Para que serve: interromper imediatamente a execução com diagnóstico claro
//   sempre que qualquer chamada Vulkan retornar código diferente de VK_SUCCESS.
// Como funciona: testa `res != VK_SUCCESS` e lança `std::runtime_error` com o
//   nome da função e o código numérico `VkResult`.
// ----------------------------------------------------------------------------
static void vkCheck(VkResult res, const char* what) {
    if (res != VK_SUCCESS) {
        throw std::runtime_error(std::string("Erro Vulkan em ") + what +
                                 " (código " + std::to_string(res) + ")");
    }
}

// ----------------------------------------------------------------------------
// Classe que armazena os índices das famílias de filas da GPU.
// Para que serve: guardar qual família de filas executa comandos gráficos
//   (rasterização) e qual apresenta imagens na janela X11.
// Como funciona: inicializa ambos os índices com `UINT32_MAX` (sentinela de
//   inválido) e fornece `isComplete()` para validar a seleção da GPU.
// ----------------------------------------------------------------------------
class QueueFamilyIndices {
public:
    static constexpr uint32_t kInvalidIndex = UINT32_MAX; // Sentinela para índice não encontrado

    uint32_t graphics = kInvalidIndex; // Índice da família com suporte a VK_QUEUE_GRAPHICS_BIT
    uint32_t present = kInvalidIndex;  // Índice da família com suporte de apresentação na Surface

    // Verifica se tanto a fila gráfica quanto a fila de apresentação foram encontradas.
    bool isComplete() const {
        return graphics != kInvalidIndex && present != kInvalidIndex;
    }
};

// ----------------------------------------------------------------------------
// Classe que encapsula o contexto central do Vulkan.
// Para que serve: isolar a inicialização da `VkInstance`, criação da superfície
//   X11 (`VkSurfaceKHR`), seleção da melhor GPU física (`VkPhysicalDevice`) e
//   criação do dispositivo lógico (`VkDevice`) com suas filas de execução.
// Como funciona: executa a sequência obrigatória do Vulkan em `init()` e
//   desmonta tudo na ordem inversa em `cleanup()`.
// ----------------------------------------------------------------------------
class VulkanContext {
public:
    // Inicializa todos os objetos centrais do Vulkan ligados à janela X11.
    // Para que serve: preparar a GPU para criar Swapchain, Pipeline e Buffers.
    // Como funciona: chama createInstance -> createSurface -> pickPhysicalDevice
    //   -> createLogicalDevice.
    void init(const x11::X11Window& window) {
        createInstance();
        createSurface(window);
        pickPhysicalDevice();
        createLogicalDevice();
    }

    // Libera Device, Surface e Instance na ordem inversa da criação.
    // Para que serve: evitar erros de validação ao encerrar o programa.
    // Como funciona: testa cada handle contra `VK_NULL_HANDLE` antes de destruir.
    void cleanup() {
        if (device_ != VK_NULL_HANDLE) {
            vkDestroyDevice(device_, nullptr);
            device_ = VK_NULL_HANDLE;
        }
        if (surface_ != VK_NULL_HANDLE) {
            vkDestroySurfaceKHR(instance_, surface_, nullptr);
            surface_ = VK_NULL_HANDLE;
        }
        if (instance_ != VK_NULL_HANDLE) {
            vkDestroyInstance(instance_, nullptr);
            instance_ = VK_NULL_HANDLE;
        }
    }

    // Encontra o índice de um tipo de memória da GPU compatível com os requisitos.
    // Para que serve: localizar um heap de memória visível pela CPU
    //   (HOST_VISIBLE | HOST_COHERENT) para o Vertex Buffer.
    // Como funciona: consulta `vkGetPhysicalDeviceMemoryProperties()` e verifica
    //   simultaneamente a máscara de bits `typeFilter` e `properties`.
    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties) const {
        VkPhysicalDeviceMemoryProperties memProps{};
        vkGetPhysicalDeviceMemoryProperties(physicalDevice_, &memProps);

        for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
            if ((typeFilter & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & properties) == properties) {
                return i;
            }
        }
        throw std::runtime_error("Tipo de memória Vulkan compatível não encontrado.");
    }

    // Retorna o handle da instância Vulkan.
    VkInstance instance() const { return instance_; }

    // Retorna o handle da superfície de apresentação ligada à janela X11.
    VkSurfaceKHR surface() const { return surface_; }

    // Retorna o handle da GPU física selecionada.
    VkPhysicalDevice physicalDevice() const { return physicalDevice_; }

    // Retorna o handle do dispositivo lógico usado para criar recursos Vulkan.
    VkDevice device() const { return device_; }

    // Retorna os índices das famílias de filas selecionadas.
    const QueueFamilyIndices& queueFamilies() const { return queueFamilies_; }

    // Retorna a fila onde os Command Buffers gráficos são submetidos.
    VkQueue graphicsQueue() const { return graphicsQueue_; }

    // Retorna a fila usada para apresentar imagens da Swapchain na tela.
    VkQueue presentQueue() const { return presentQueue_; }

private:
    VkInstance instance_ = VK_NULL_HANDLE;             // Conexão principal da aplicação com o loader Vulkan
    VkSurfaceKHR surface_ = VK_NULL_HANDLE;            // Abstração Vulkan da janela X11 para exibição
    VkPhysicalDevice physicalDevice_ = VK_NULL_HANDLE; // GPU física escolhida no sistema
    VkDevice device_ = VK_NULL_HANDLE;                 // Interface lógica da GPU escolhida
    QueueFamilyIndices queueFamilies_{};               // Índices de filas gráfica e de apresentação
    VkQueue graphicsQueue_ = VK_NULL_HANDLE;           // Fila de comandos gráficos
    VkQueue presentQueue_ = VK_NULL_HANDLE;            // Fila de apresentação na tela

    // Procura famílias de filas que suportem comandos gráficos e apresentação X11.
    // Para que serve: mapear quais filas da GPU podem desenhar e exibir quadros.
    // Como funciona: enumera as famílias via `vkGetPhysicalDeviceQueueFamilyProperties`,
    //   verifica o bit `VK_QUEUE_GRAPHICS_BIT` e testa `vkGetPhysicalDeviceSurfaceSupportKHR`,
    //   dando preferência a uma única família que suporte ambos.
    static QueueFamilyIndices findQueueFamilies(VkPhysicalDevice device, VkSurfaceKHR surface) {
        QueueFamilyIndices indices;

        uint32_t count = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, nullptr);
        std::vector<VkQueueFamilyProperties> families(count);
        vkGetPhysicalDeviceQueueFamilyProperties(device, &count, families.data());

        for (uint32_t i = 0; i < count; ++i) {
            if (families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) {
                indices.graphics = i;
            }

            VkBool32 presentSupport = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(device, i, surface, &presentSupport);
            if (presentSupport == VK_TRUE) {
                indices.present = i;
            }

            // Prefere uma única família capaz de desenhar e apresentar na janela.
            if ((families[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) && presentSupport == VK_TRUE) {
                indices.graphics = i;
                indices.present = i;
                break;
            }
        }

        return indices;
    }

    // Verifica se a GPU física possui a extensão obrigatória `VK_KHR_swapchain`.
    // Para que serve: garantir que a GPU possa enviar quadros para uma janela.
    // Como funciona: compara o nome de cada extensão disponível com `VK_KHR_SWAPCHAIN_EXTENSION_NAME`.
    static bool supportsSwapchainExtension(VkPhysicalDevice device) {
        uint32_t extCount = 0;
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extCount, nullptr);
        std::vector<VkExtensionProperties> exts(extCount);
        vkEnumerateDeviceExtensionProperties(device, nullptr, &extCount, exts.data());

        for (const auto& ext : exts) {
            if (std::strcmp(ext.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0) {
                return true;
            }
        }
        return false;
    }

    // Cria a VkInstance habilitando extensões de superfície X11 e portabilidade.
    // Para que serve: inicializar o driver Vulkan para esta aplicação.
    // Como funciona: preenche `VkApplicationInfo` (Vulkan 1.0), solicita
    //   `VK_KHR_surface` e `VK_KHR_xlib_surface`, e habilita portabilidade se disponível.
    void createInstance() {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "Triangulo RGB Dominante com Letra J";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.pEngineName = "Sem Engine";
        appInfo.engineVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.apiVersion = VK_API_VERSION_1_0;

        std::vector<const char*> extensions = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            VK_KHR_XLIB_SURFACE_EXTENSION_NAME,
        };

        uint32_t availCount = 0;
        vkEnumerateInstanceExtensionProperties(nullptr, &availCount, nullptr);
        std::vector<VkExtensionProperties> availExts(availCount);
        vkEnumerateInstanceExtensionProperties(nullptr, &availCount, availExts.data());

        VkInstanceCreateFlags flags = 0;
        for (const auto& ext : availExts) {
            if (std::strcmp(ext.extensionName, VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME) == 0) {
                extensions.push_back(VK_KHR_PORTABILITY_ENUMERATION_EXTENSION_NAME);
                flags |= VK_INSTANCE_CREATE_ENUMERATE_PORTABILITY_BIT_KHR;
                break;
            }
        }

        VkInstanceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.flags = flags;
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();

        vkCheck(vkCreateInstance(&createInfo, nullptr, &instance_), "vkCreateInstance");
    }

    // Liga a janela X11 ao objeto `VkSurfaceKHR` para apresentação de imagens.
    // Para que serve: conectar a janela do sistema operacional ao Vulkan.
    // Como funciona: passa `window.display()` e `window.window()` para `vkCreateXlibSurfaceKHR`.
    void createSurface(const x11::X11Window& window) {
        VkXlibSurfaceCreateInfoKHR surfaceInfo{};
        surfaceInfo.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
        surfaceInfo.dpy = window.display();
        surfaceInfo.window = window.window();

        vkCheck(vkCreateXlibSurfaceKHR(instance_, &surfaceInfo, nullptr, &surface_),
                "vkCreateXlibSurfaceKHR");
    }

    // Avalia e escolhe a GPU física mais adequada (priorizando GPU dedicada).
    // Para que serve: selecionar o adaptador gráfico que executará a renderização.
    // Como funciona: enumera dispositivos, filtra os que possuem swapchain, filas
    //   completas e formatos/modos de superfície válidos, e pontua por tipo
    //   (Discreta = 100 > Integrada = 50 > Virtual = 20 > Outra/CPU = 1).
    void pickPhysicalDevice() {
        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(instance_, &deviceCount, nullptr);
        if (deviceCount == 0) {
            throw std::runtime_error("Nenhuma GPU com suporte ao Vulkan encontrada.");
        }

        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(instance_, &deviceCount, devices.data());

        int bestScore = -1;
        for (VkPhysicalDevice candidate : devices) {
            if (!supportsSwapchainExtension(candidate)) {
                continue;
            }

            const QueueFamilyIndices indices = findQueueFamilies(candidate, surface_);
            if (!indices.isComplete()) {
                continue;
            }

            uint32_t formatCount = 0;
            uint32_t modeCount = 0;
            vkGetPhysicalDeviceSurfaceFormatsKHR(candidate, surface_, &formatCount, nullptr);
            vkGetPhysicalDeviceSurfacePresentModesKHR(candidate, surface_, &modeCount, nullptr);
            if (formatCount == 0 || modeCount == 0) {
                continue;
            }

            VkPhysicalDeviceProperties props{};
            vkGetPhysicalDeviceProperties(candidate, &props);

            int score = 1;
            if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU) {
                score = 100;
            } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU) {
                score = 50;
            } else if (props.deviceType == VK_PHYSICAL_DEVICE_TYPE_VIRTUAL_GPU) {
                score = 20;
            }

            if (score > bestScore) {
                bestScore = score;
                physicalDevice_ = candidate;
                queueFamilies_ = indices;
            }
        }

        if (physicalDevice_ == VK_NULL_HANDLE) {
            throw std::runtime_error("Nenhuma GPU compatível com Swapchain encontrada.");
        }

        VkPhysicalDeviceProperties chosenProps{};
        vkGetPhysicalDeviceProperties(physicalDevice_, &chosenProps);
        std::cout << "Renderizando em tempo real com Vulkan na GPU: "
                  << chosenProps.deviceName << '\n';
        std::cout << "Pressione ESC, Q ou feche a janela para sair.\n";
    }

    // Cria o dispositivo lógico (`VkDevice`) e obtém os handles das filas.
    // Para que serve: abrir a interface de trabalho sobre a GPU escolhida.
    // Como funciona: cria uma fila por índice único (gráficos/apresentação),
    //   ativa `VK_KHR_swapchain` e recupera `graphicsQueue_` e `presentQueue_`.
    void createLogicalDevice() {
        std::vector<uint32_t> uniqueFamilies = {queueFamilies_.graphics};
        if (queueFamilies_.present != queueFamilies_.graphics) {
            uniqueFamilies.push_back(queueFamilies_.present);
        }

        const float queuePriority = 1.0f;
        std::vector<VkDeviceQueueCreateInfo> queueInfos;
        for (uint32_t family : uniqueFamilies) {
            VkDeviceQueueCreateInfo qci{};
            qci.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
            qci.queueFamilyIndex = family;
            qci.queueCount = 1;
            qci.pQueuePriorities = &queuePriority;
            queueInfos.push_back(qci);
        }

        const char* deviceExtensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
        VkPhysicalDeviceFeatures features{};

        VkDeviceCreateInfo deviceInfo{};
        deviceInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceInfo.queueCreateInfoCount = static_cast<uint32_t>(queueInfos.size());
        deviceInfo.pQueueCreateInfos = queueInfos.data();
        deviceInfo.enabledExtensionCount = 1;
        deviceInfo.ppEnabledExtensionNames = deviceExtensions;
        deviceInfo.pEnabledFeatures = &features;

        vkCheck(vkCreateDevice(physicalDevice_, &deviceInfo, nullptr, &device_), "vkCreateDevice");

        vkGetDeviceQueue(device_, queueFamilies_.graphics, 0, &graphicsQueue_);
        vkGetDeviceQueue(device_, queueFamilies_.present, 0, &presentQueue_);
    }
};

// ----------------------------------------------------------------------------
// Classe que gerencia a Swapchain, ImageViews e Framebuffers de apresentação.
// Para que serve: manter a fila circular de imagens que serão desenhadas pela
//   GPU e exibidas na janela sem tearing, além de reconstruí-las quando o
//   usuário redimensionar a janela.
// Como funciona: consulta capacidades da superfície, seleciona formato UNORM
//   (para blending linear fiel) e modo de apresentação (MAILBOX ou FIFO), cria
//   a `VkSwapchainKHR`, envolve cada imagem em uma `VkImageView` 2D e vincula
//   cada view a um `VkFramebuffer` compatível com o `VkRenderPass`.
// ----------------------------------------------------------------------------
class VulkanSwapchain {
public:
    // Cria a Swapchain e as respectivas ImageViews para a janela atual.
    // Para que serve: alocar os alvos de renderização na criação ou recriação.
    // Como funciona: executa `createSwapchain()` seguido de `createImageViews()`.
    void create(const VulkanContext& ctx, const x11::X11Window& window) {
        createSwapchain(ctx, window);
        createImageViews(ctx.device());
        createDepthResources(ctx);
    }

    // Cria um `VkFramebuffer` para cada imagem da Swapchain ligado ao RenderPass.
    // Para que serve: vincular a ImageView de destino à estrutura esperada pelo
    //   comando `vkCmdBeginRenderPass()`.
    // Como funciona: percorre `imageViews_` e chama `vkCreateFramebuffer()` com
    //   a resolução exata `extent_`.
    void createFramebuffers(VkDevice device, VkRenderPass renderPass) {
        framebuffers_.resize(imageViews_.size());

        for (size_t i = 0; i < imageViews_.size(); ++i) {
            std::array<VkImageView, 2> attachments = {imageViews_[i], depthImageView_};
            VkFramebufferCreateInfo fbInfo{};
            fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            fbInfo.renderPass = renderPass;
            fbInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
            fbInfo.pAttachments = attachments.data();
            fbInfo.width = extent_.width;
            fbInfo.height = extent_.height;
            fbInfo.layers = 1;

            vkCheck(vkCreateFramebuffer(device, &fbInfo, nullptr, &framebuffers_[i]),
                    "vkCreateFramebuffer");
        }
    }

    // Reconstrói toda a Swapchain quando a janela muda de tamanho.
    // Para que serve: adaptar a resolução das imagens sem reiniciar o aplicativo.
    // Como funciona: aguarda a GPU ficar ociosa (`vkDeviceWaitIdle`), limpa os
    //   recursos antigos e recria Swapchain, ImageViews e Framebuffers.
    void recreate(const VulkanContext& ctx, const x11::X11Window& window, VkRenderPass renderPass) {
        vkDeviceWaitIdle(ctx.device());
        cleanup(ctx.device());
        create(ctx, window);
        createFramebuffers(ctx.device(), renderPass);
    }

    // Libera Framebuffers, ImageViews e a própria Swapchain.
    // Para que serve: liberar memória de vídeo associada às imagens de tela.
    // Como funciona: destrói na ordem inversa de dependência.
    void createDepthResources(const VulkanContext& ctx) {
        const VkDevice device = ctx.device();
        VkImageCreateInfo imageInfo{};
        imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imageInfo.imageType = VK_IMAGE_TYPE_2D;
        imageInfo.extent = {extent_.width, extent_.height, 1};
        imageInfo.mipLevels = 1;
        imageInfo.arrayLayers = 1;
        imageInfo.format = VK_FORMAT_D32_SFLOAT;
        imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        imageInfo.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
        imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        vkCheck(vkCreateImage(device, &imageInfo, nullptr, &depthImage_), "vkCreateImage(depth)");

        VkMemoryRequirements memReq{};
        vkGetImageMemoryRequirements(device, depthImage_, &memReq);

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReq.size;
        allocInfo.memoryTypeIndex = ctx.findMemoryType(memReq.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

        vkCheck(vkAllocateMemory(device, &allocInfo, nullptr, &depthMemory_), "vkAllocateMemory(depth)");
        vkCheck(vkBindImageMemory(device, depthImage_, depthMemory_, 0), "vkBindImageMemory(depth)");

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = depthImage_;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_D32_SFLOAT;
        viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        viewInfo.subresourceRange.baseMipLevel = 0;
        viewInfo.subresourceRange.levelCount = 1;
        viewInfo.subresourceRange.baseArrayLayer = 0;
        viewInfo.subresourceRange.layerCount = 1;

        vkCheck(vkCreateImageView(device, &viewInfo, nullptr, &depthImageView_), "vkCreateImageView(depth)");
    }

    void cleanup(VkDevice device) {
        if (depthImageView_ != VK_NULL_HANDLE) {
            vkDestroyImageView(device, depthImageView_, nullptr);
            depthImageView_ = VK_NULL_HANDLE;
        }
        if (depthImage_ != VK_NULL_HANDLE) {
            vkDestroyImage(device, depthImage_, nullptr);
            depthImage_ = VK_NULL_HANDLE;
        }
        if (depthMemory_ != VK_NULL_HANDLE) {
            vkFreeMemory(device, depthMemory_, nullptr);
            depthMemory_ = VK_NULL_HANDLE;
        }
        for (VkFramebuffer fb : framebuffers_) {
            vkDestroyFramebuffer(device, fb, nullptr);
        }
        framebuffers_.clear();

        for (VkImageView view : imageViews_) {
            vkDestroyImageView(device, view, nullptr);
        }
        imageViews_.clear();

        if (swapchain_ != VK_NULL_HANDLE) {
            vkDestroySwapchainKHR(device, swapchain_, nullptr);
            swapchain_ = VK_NULL_HANDLE;
        }
    }

    // Retorna o handle da Swapchain ativa.
    VkSwapchainKHR handle() const { return swapchain_; }

    // Retorna o formato de pixel escolhido para a Swapchain.
    VkFormat format() const { return format_; }

    // Retorna a resolução (largura x altura) das imagens da Swapchain.
    VkExtent2D extent() const { return extent_; }

    // Retorna o Framebuffer correspondente ao índice de imagem adquirido.
    VkFramebuffer framebuffer(uint32_t index) const { return framebuffers_[index]; }
    VkImage image(uint32_t index) const { return images_[index]; }

private:
    VkSwapchainKHR swapchain_ = VK_NULL_HANDLE;     // Fila de imagens apresentáveis
    VkFormat format_ = VK_FORMAT_B8G8R8A8_UNORM;     // Formato de cor escolhido
    VkExtent2D extent_{};                            // Dimensões atuais em pixels
    std::vector<VkImage> images_;                    // Imagens pertencentes à Swapchain
    std::vector<VkImageView> imageViews_;            // Visões 2D sobre cada imagem
    std::vector<VkFramebuffer> framebuffers_;        // Framebuffers associados ao RenderPass
    VkImage depthImage_ = VK_NULL_HANDLE;
    VkDeviceMemory depthMemory_ = VK_NULL_HANDLE;
    VkImageView depthImageView_ = VK_NULL_HANDLE;

    // Seleciona formato linear UNORM para que o cálculo de opacidade alpha seja fiel.
    // Para que serve: evitar distorções não-lineares de transparência causadas por
    //   conversões sRGB automáticas durante o Alpha Blending em hardware.
    // Como funciona: consulta `vkGetPhysicalDeviceSurfaceFormatsKHR` e busca
    //   `B8G8R8A8_UNORM` ou `R8G8B8A8_UNORM` no espaço `SRGB_NONLINEAR`.
    static VkSurfaceFormatKHR chooseSurfaceFormat(const VulkanContext& ctx) {
        uint32_t count = 0;
        vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physicalDevice(), ctx.surface(), &count, nullptr);
        std::vector<VkSurfaceFormatKHR> formats(count);
        vkGetPhysicalDeviceSurfaceFormatsKHR(ctx.physicalDevice(), ctx.surface(), &count, formats.data());

        for (const auto& fmt : formats) {
            if ((fmt.format == VK_FORMAT_B8G8R8A8_UNORM ||
                 fmt.format == VK_FORMAT_R8G8B8A8_UNORM) &&
                fmt.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR) {
                return fmt;
            }
        }
        return formats[0];
    }

    // Escolhe MAILBOX (baixa latência sem tearing) se disponível, ou FIFO (V-Sync).
    // Para que serve: definir a política de troca entre buffer frontal e traseiro.
    // Como funciona: consulta os modos suportados pela superfície e prioriza
    //   `VK_PRESENT_MODE_MAILBOX_KHR`, usando `VK_PRESENT_MODE_FIFO_KHR` como fallback garantido.
    static VkPresentModeKHR choosePresentMode(const VulkanContext& ctx) {
        uint32_t count = 0;
        vkGetPhysicalDeviceSurfacePresentModesKHR(ctx.physicalDevice(), ctx.surface(), &count, nullptr);
        std::vector<VkPresentModeKHR> modes(count);
        vkGetPhysicalDeviceSurfacePresentModesKHR(ctx.physicalDevice(), ctx.surface(), &count, modes.data());

        for (VkPresentModeKHR mode : modes) {
            if (mode == VK_PRESENT_MODE_MAILBOX_KHR) {
                return mode;
            }
        }
        return VK_PRESENT_MODE_FIFO_KHR;
    }

    // Cria a `VkSwapchainKHR` e obtém os handles `VkImage` gerenciados por ela.
    // Para que serve: inicializar a fila de quadros da janela.
    // Como funciona: calcula a extensão limitada por `minImageExtent..maxImageExtent`,
    //   define `minImageCount + 1` imagens (triple buffering quando possível),
    //   configura compartilhamento entre filas e chama `vkCreateSwapchainKHR()`.
    void createSwapchain(const VulkanContext& ctx, const x11::X11Window& window) {
        VkSurfaceCapabilitiesKHR caps{};
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(ctx.physicalDevice(), ctx.surface(), &caps);

        const VkSurfaceFormatKHR surfaceFormat = chooseSurfaceFormat(ctx);
        const VkPresentModeKHR presentMode = choosePresentMode(ctx);

        VkExtent2D extent{};
        if (caps.currentExtent.width != std::numeric_limits<uint32_t>::max()) {
            extent = caps.currentExtent;
        } else {
            extent.width = std::clamp(window.width(), caps.minImageExtent.width, caps.maxImageExtent.width);
            extent.height = std::clamp(window.height(), caps.minImageExtent.height, caps.maxImageExtent.height);
        }

        uint32_t imageCount = caps.minImageCount + 1;
        if (caps.maxImageCount > 0 && imageCount > caps.maxImageCount) {
            imageCount = caps.maxImageCount;
        }

        VkSwapchainCreateInfoKHR createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createInfo.surface = ctx.surface();
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = surfaceFormat.format;
        createInfo.imageColorSpace = surfaceFormat.colorSpace;
        createInfo.imageExtent = extent;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;

        const auto& qf = ctx.queueFamilies();
        const uint32_t familyIndices[] = {qf.graphics, qf.present};
        if (qf.graphics != qf.present) {
            createInfo.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
            createInfo.queueFamilyIndexCount = 2;
            createInfo.pQueueFamilyIndices = familyIndices;
        } else {
            createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        }

        createInfo.preTransform = caps.currentTransform;
        createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        createInfo.presentMode = presentMode;
        createInfo.clipped = VK_TRUE;

        vkCheck(vkCreateSwapchainKHR(ctx.device(), &createInfo, nullptr, &swapchain_),
                "vkCreateSwapchainKHR");

        uint32_t actualCount = 0;
        vkGetSwapchainImagesKHR(ctx.device(), swapchain_, &actualCount, nullptr);
        images_.resize(actualCount);
        vkGetSwapchainImagesKHR(ctx.device(), swapchain_, &actualCount, images_.data());

        format_ = surfaceFormat.format;
        extent_ = extent;
    }

    // Cria uma `VkImageView` 2D para cada imagem da Swapchain.
    // Para que serve: descrever ao pipeline como interpretar os pixels de cada `VkImage`.
    // Como funciona: configura `VK_IMAGE_VIEW_TYPE_2D` com aspecto de cor e 1 nível/camada.
    void createImageViews(VkDevice device) {
        imageViews_.resize(images_.size());

        for (size_t i = 0; i < images_.size(); ++i) {
            VkImageViewCreateInfo viewInfo{};
            viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            viewInfo.image = images_[i];
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = format_;
            viewInfo.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
            viewInfo.subresourceRange.baseMipLevel = 0;
            viewInfo.subresourceRange.levelCount = 1;
            viewInfo.subresourceRange.baseArrayLayer = 0;
            viewInfo.subresourceRange.layerCount = 1;

            vkCheck(vkCreateImageView(device, &viewInfo, nullptr, &imageViews_[i]),
                    "vkCreateImageView");
        }
    }
};

// ----------------------------------------------------------------------------
// Classe que encapsula o RenderPass, o PipelineLayout e o Graphics Pipeline.
// Para que serve: configurar toda a cadeia de processamento da GPU (da leitura
//   dos vértices até a aplicação do Alpha Blending no framebuffer).
// Como funciona: cria um RenderPass com limpeza automática de cor, carrega os
//   shaders SPIR-V embutidos, vincula o layout da classe `Vertex`, ativa
//   Viewport/Scissor dinâmicos, configura o rasterizador de preenchimento e
//   aplica a regra `BlendRule::createAlphaOverAttachment()`.
// ----------------------------------------------------------------------------
class GraphicsPipeline {
public:
    // Constrói o RenderPass e o Graphics Pipeline completos.
    // Para que serve: preparar o estado completo de renderização da GPU.
    // Como funciona: chama `createRenderPass()` e `createGraphicsPipeline()`.
    void create(VkDevice device, VkFormat swapchainFormat) {
        createRenderPass(device, swapchainFormat);
        createGraphicsPipeline(device);
    }

    // Libera Pipeline, PipelineLayout e RenderPass.
    // Para que serve: desalocar objetos de estado gráfico na GPU.
    // Como funciona: destrói na ordem inversa à criação verificando `VK_NULL_HANDLE`.
    void cleanup(VkDevice device) {
        if (pipeline_ != VK_NULL_HANDLE) {
            vkDestroyPipeline(device, pipeline_, nullptr);
            pipeline_ = VK_NULL_HANDLE;
        }
        if (layout_ != VK_NULL_HANDLE) {
            vkDestroyPipelineLayout(device, layout_, nullptr);
            layout_ = VK_NULL_HANDLE;
        }
        if (renderPass_ != VK_NULL_HANDLE) {
            vkDestroyRenderPass(device, renderPass_, nullptr);
            renderPass_ = VK_NULL_HANDLE;
        }
    }

    // Retorna o handle do RenderPass usado ao iniciar o desenho de cada quadro.
    VkRenderPass renderPass() const { return renderPass_; }

    // Retorna o handle do PipelineLayout (usado para enviar Push Constants).
    VkPipelineLayout layout() const { return layout_; }

    // Retorna o handle do Graphics Pipeline vinculado antes de `vkCmdDraw()`.
    VkPipeline handle() const { return pipeline_; }

private:
    VkRenderPass renderPass_ = VK_NULL_HANDLE;   // Descrição das operações sobre o anexo de cor
    VkPipelineLayout layout_ = VK_NULL_HANDLE;   // Interface de Push Constants do pipeline
    VkPipeline pipeline_ = VK_NULL_HANDLE;       // Estado compilado completo do pipeline gráfico

    // Empacota um array binário SPIR-V em um objeto `VkShaderModule`.
    // Para que serve: carregar o bytecode de shader diretamente para o driver Vulkan.
    // Como funciona: preenche `VkShaderModuleCreateInfo` com `codeSize` em bytes e `pCode`.
    static VkShaderModule createShaderModule(VkDevice device, const uint32_t* code, size_t sizeBytes) {
        VkShaderModuleCreateInfo info{};
        info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        info.codeSize = sizeBytes;
        info.pCode = code;

        VkShaderModule module = VK_NULL_HANDLE;
        vkCheck(vkCreateShaderModule(device, &info, nullptr, &module), "vkCreateShaderModule");
        return module;
    }

    // Define como a imagem de destino é limpa, desenhada e preparada para exibição.
    // Para que serve: descrever o ciclo de vida do anexo de cor em cada quadro.
    // Como funciona: configura `loadOp = CLEAR` (limpa para o fundo escuro),
    //   `storeOp = STORE` (preserva o desenho), transição para `PRESENT_SRC_KHR`
    //   e uma `VkSubpassDependency` garantindo sincronia de escrita de cor.
    void createRenderPass(VkDevice device, VkFormat swapchainFormat) {
        VkAttachmentDescription colorAttachment{};
        colorAttachment.format = swapchainFormat;
        colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef{};
        colorRef.attachment = 0;
        colorRef.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

        // [Z-BUFFER] Anexo de profundidade (D32_SFLOAT)
        VkAttachmentDescription depthAttachment{};
        depthAttachment.format = VK_FORMAT_D32_SFLOAT;
        depthAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
        depthAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        depthAttachment.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        depthAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        depthAttachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        depthAttachment.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference depthRef{};
        depthRef.attachment = 1;
        depthRef.layout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;
        subpass.pDepthStencilAttachment = &depthRef;

        // Barreira implícita garantindo que o estágio de saída de cor aguarde a aquisição.
        VkSubpassDependency dependency{};
        dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
        dependency.dstSubpass = 0;
        dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                  VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dependency.srcAccessMask = 0;
        dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT |
                                  VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT |
                                   VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        std::array<VkAttachmentDescription, 2> attachments = {colorAttachment, depthAttachment};
        VkRenderPassCreateInfo renderPassInfo{};
        renderPassInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        renderPassInfo.attachmentCount = static_cast<uint32_t>(attachments.size());
        renderPassInfo.pAttachments = attachments.data();
        renderPassInfo.subpassCount = 1;
        renderPassInfo.pSubpasses = &subpass;
        renderPassInfo.dependencyCount = 1;
        renderPassInfo.pDependencies = &dependency;

        vkCheck(vkCreateRenderPass(device, &renderPassInfo, nullptr, &renderPass_),
                "vkCreateRenderPass");
    }

    // Configura todos os estágios fixos e programáveis do pipeline gráfico.
    // Para que serve: compilar o pipeline único usado para desenhar toda a cena.
    // Como funciona: conecta os dois módulos SPIR-V, descreve os vértices com
    //   `Vertex`, usa topologia `TRIANGLE_LIST`, habilita estado dinâmico de
    //   Viewport/Scissor, desativa face culling, aplica `BlendRule` e registra
    //   o range de Push Constants para `AspectRatioRule`.
    void createGraphicsPipeline(VkDevice device) {
        VkShaderModule vertModule = createShaderModule(device, kVertexShaderSpv, sizeof(kVertexShaderSpv));
        VkShaderModule fragModule = createShaderModule(device, kFragmentShaderSpv, sizeof(kFragmentShaderSpv));

        VkPipelineShaderStageCreateInfo vertStage{};
        vertStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        vertStage.stage = VK_SHADER_STAGE_VERTEX_BIT;
        vertStage.module = vertModule;
        vertStage.pName = "main";

        VkPipelineShaderStageCreateInfo fragStage{};
        fragStage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        fragStage.stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        fragStage.module = fragModule;
        fragStage.pName = "main";

        VkPipelineShaderStageCreateInfo shaderStages[] = {vertStage, fragStage};

        const auto bindingDesc = Vertex::getBindingDescription();
        const auto attrDescs = Vertex::getAttributeDescriptions();

        VkPipelineVertexInputStateCreateInfo vertexInput{};
        vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vertexInput.vertexBindingDescriptionCount = 1;
        vertexInput.pVertexBindingDescriptions = &bindingDesc;
        vertexInput.vertexAttributeDescriptionCount = static_cast<uint32_t>(attrDescs.size());
        vertexInput.pVertexAttributeDescriptions = attrDescs.data();

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

        // Viewport e Scissor dinâmicos permitem redimensionar a janela sem recriar o pipeline.
        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.scissorCount = 1;

        std::array<VkDynamicState, 2> dynamicStates = {
            VK_DYNAMIC_STATE_VIEWPORT,
            VK_DYNAMIC_STATE_SCISSOR,
        };
        VkPipelineDynamicStateCreateInfo dynamicState{};
        dynamicState.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
        dynamicState.dynamicStateCount = static_cast<uint32_t>(dynamicStates.size());
        dynamicState.pDynamicStates = dynamicStates.data();

        VkPipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.cullMode = VK_CULL_MODE_NONE; // Desenha independentemente da orientação horária/anti-horária
        rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rasterizer.lineWidth = 1.0f;

        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        // Aplica a regra de Alpha Blending Porter-Duff "Over" definida em BlendRule.
        const VkPipelineColorBlendAttachmentState blendAttachment =
            BlendRule::createAlphaOverAttachment();

        VkPipelineColorBlendStateCreateInfo colorBlending{};
        colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlending.attachmentCount = 1;
        colorBlending.pAttachments = &blendAttachment;

        // Push constant para enviar o fator de escala (AspectRatioRule) ao Vertex Shader.
        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pushRange.offset = 0;
        pushRange.size = AspectRatioRule::sizeBytes();

        VkPipelineLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushRange;

        vkCheck(vkCreatePipelineLayout(device, &layoutInfo, nullptr, &layout_),
                "vkCreatePipelineLayout");

        // [Z-BUFFER] Habilita teste e escrita de profundidade (Z-buffer)
        VkPipelineDepthStencilStateCreateInfo depthStencil{};
        depthStencil.sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO;
        depthStencil.depthTestEnable = VK_TRUE;
        depthStencil.depthWriteEnable = VK_TRUE;
        depthStencil.depthCompareOp = VK_COMPARE_OP_LESS;
        depthStencil.depthBoundsTestEnable = VK_FALSE;
        depthStencil.stencilTestEnable = VK_FALSE;

        VkGraphicsPipelineCreateInfo pipelineInfo{};
        pipelineInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipelineInfo.stageCount = 2;
        pipelineInfo.pStages = shaderStages;
        pipelineInfo.pVertexInputState = &vertexInput;
        pipelineInfo.pInputAssemblyState = &inputAssembly;
        pipelineInfo.pViewportState = &viewportState;
        pipelineInfo.pRasterizationState = &rasterizer;
        pipelineInfo.pMultisampleState = &multisampling;
        pipelineInfo.pDepthStencilState = &depthStencil;
        pipelineInfo.pColorBlendState = &colorBlending;
        pipelineInfo.pDynamicState = &dynamicState;
        pipelineInfo.layout = layout_;
        pipelineInfo.renderPass = renderPass_;
        pipelineInfo.subpass = 0;

        vkCheck(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipelineInfo,
                                          nullptr, &pipeline_),
                "vkCreateGraphicsPipelines");

        vkDestroyShaderModule(device, fragModule, nullptr);
        vkDestroyShaderModule(device, vertModule, nullptr);
    }
};

// ----------------------------------------------------------------------------
// Classe que encapsula o Vertex Buffer na memória da GPU.
// Para que serve: armazenar a lista linear de vértices gerada por
//   `SceneComposer` para leitura rápida pela GPU durante `vkCmdDraw()`.
// Como funciona: cria um `VkBuffer` com uso `VK_BUFFER_USAGE_VERTEX_BUFFER_BIT`,
//   aloca memória `HOST_VISIBLE | HOST_COHERENT`, mapeia para o espaço da CPU
//   via `vkMapMemory()`, copia os vértices com `std::memcpy()` e desmapeia.
// ----------------------------------------------------------------------------
class VertexBuffer {
public:
    // Aloca o buffer na GPU e envia o vetor de vértices fornecido.
    // Para que serve: transferir a geometria construída na CPU para a GPU.
    // Como funciona: valida vetor não-vazio, cria buffer, consulta requisitos de
    //   alinhamento/memória, aloca e copia os bytes.
    void upload(const VulkanContext& ctx, const std::vector<Vertex>& vertices) {
        if (vertices.empty()) {
            throw std::invalid_argument("Não é possível criar VertexBuffer vazio.");
        }

        vertexCount_ = static_cast<uint32_t>(vertices.size());
        const VkDeviceSize bufferSize = sizeof(Vertex) * vertices.size();

        VkBufferCreateInfo bufferInfo{};
        bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufferInfo.size = bufferSize;
        bufferInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        vkCheck(vkCreateBuffer(ctx.device(), &bufferInfo, nullptr, &buffer_), "vkCreateBuffer");

        VkMemoryRequirements memReq{};
        vkGetBufferMemoryRequirements(ctx.device(), buffer_, &memReq);

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReq.size;
        allocInfo.memoryTypeIndex = ctx.findMemoryType(
            memReq.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        vkCheck(vkAllocateMemory(ctx.device(), &allocInfo, nullptr, &memory_),
                "vkAllocateMemory");
        vkCheck(vkBindBufferMemory(ctx.device(), buffer_, memory_, 0),
                "vkBindBufferMemory");

        void* data = nullptr;
        vkCheck(vkMapMemory(ctx.device(), memory_, 0, bufferSize, 0, &data), "vkMapMemory");
        std::memcpy(data, vertices.data(), static_cast<size_t>(bufferSize));
        vkUnmapMemory(ctx.device(), memory_);
    }

    // Destrói o buffer e libera a memória alocada na GPU.
    // Para que serve: evitar vazamento de VRAM ao encerrar a aplicação.
    // Como funciona: libera `buffer_` antes de `memory_` e zera os contadores.
    void cleanup(VkDevice device) {
        if (buffer_ != VK_NULL_HANDLE) {
            vkDestroyBuffer(device, buffer_, nullptr);
            buffer_ = VK_NULL_HANDLE;
        }
        if (memory_ != VK_NULL_HANDLE) {
            vkFreeMemory(device, memory_, nullptr);
            memory_ = VK_NULL_HANDLE;
        }
        vertexCount_ = 0;
    }

    // Retorna o handle `VkBuffer` para vinculação com `vkCmdBindVertexBuffers()`.
    VkBuffer handle() const { return buffer_; }

    // Retorna a quantidade total de vértices armazenados para `vkCmdDraw()`.
    uint32_t vertexCount() const { return vertexCount_; }

private:
    VkBuffer buffer_ = VK_NULL_HANDLE;       // Objeto de buffer Vulkan
    VkDeviceMemory memory_ = VK_NULL_HANDLE; // Bloco de memória associado ao buffer
    uint32_t vertexCount_ = 0;               // Quantidade total de vértices da cena
};

// Adiciona um círculo/ponto indicador NPR (Non-Photorealistic Rendering) no plano XY em (cx, cy, cz).
inline void appendNprCircle(std::vector<Vertex>& out,
                            float cx, float cy, float cz,
                            float radius,
                            float r, float g, float b, float a = 1.0f,
                            int segments = 24) {
    constexpr float kTwoPi = 6.28318530718f;
    for (int i = 0; i < segments; ++i) {
        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segments);
        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segments);
        out.push_back(Vertex{cx, cy, cz, r, g, b, a});
        out.push_back(Vertex{cx + radius * std::cos(a0), cy + radius * std::sin(a0), cz, r, g, b, a});
        out.push_back(Vertex{cx + radius * std::cos(a1), cy + radius * std::sin(a1), cz, r, g, b, a});
    }
}

// ----------------------------------------------------------------------------
// Classe orquestradora da aplicação Vulkan em tempo real.
// Para que serve: coordenar o ciclo de vida completo da janela X11, dos
//   subsistemas Vulkan, da gravação dos Command Buffers e da sincronização
//   entre CPU e GPU.
// Como funciona: instancia a regra `OpacityVisibilityRule` (triângulo = 0.95,
//   letra J = 0.20), compõe a cena com `SceneComposer::createDefaultScene()`,
//   inicializa o Vulkan, executa o loop em tempo real `drawFrame()` com 2
//   frames em voo (double buffering via Semáforos e Fences) e faz cleanup.
// ----------------------------------------------------------------------------
class TriangleJApp {
public:
    // Ponto de entrada principal da aplicação: cria janela, inicializa, roda e limpa.
    // Para que serve: encapsular toda a execução da cena em tempo real.
    // Como funciona: executa a sequência ordenada window -> init -> loop -> cleanup.
    void run() {
        window_.create(800, 600, "Vulkan Tempo Real - Triângulo RGB Dominante + Letra J");
        initVulkan();
        captureViewprints();
        mainLoop();
        cleanup();
    }

private:
    static constexpr int kMaxFramesInFlight = 2; // Quantidade de quadros simultâneos CPU/GPU

    OpacityVisibilityRule visibilityRule_{}; // Regra de opacidade (triângulo 0.95 > letra 0.20)
    x11::X11Window window_{};                // Janela gráfica X11 gerenciada por RAII
    VulkanContext context_{};                // Instância, superfície, GPU e filas
    VulkanSwapchain swapchain_{};            // Fila de imagens e framebuffers de tela
    GraphicsPipeline pipeline_{};            // RenderPass, shaders e pipeline de blending
    VertexBuffer vertexBuffer_{};            // Geometria composta enviada à memória da GPU
    uint32_t legendStartVertex_ = 0;         // Índice inicial dos vértices da legenda NPR
    std::array<std::pair<uint32_t, uint32_t>, 5> legendRanges_{}; // (offset, count) por viewport

    VkCommandPool commandPool_ = VK_NULL_HANDLE;            // Pool alocador de Command Buffers
    std::vector<VkCommandBuffer> commandBuffers_;           // 1 Command Buffer por quadro em voo

    std::vector<VkSemaphore> imageAvailableSemaphores_;     // Sinaliza imagem adquirida (GPU<->GPU)
    std::vector<VkSemaphore> renderFinishedSemaphores_;     // Sinaliza renderização concluída (GPU<->GPU)
    std::vector<VkFence> inFlightFences_;                   // Impede CPU de sobrescrever quadro em execução
    uint32_t currentFrame_ = 0;                             // Índice cíclico [0..kMaxFramesInFlight-1]

    // Inicializa todos os módulos gráficos e envia a geometria da cena à GPU.
    // Para que serve: preparar o estado completo do Vulkan antes do primeiro quadro.
    // Como funciona: inicializa contexto, swapchain, pipeline e framebuffers;
    //   constrói a cena segundo `visibilityRule_` via `SceneComposer`, imprime
    //   o resumo das camadas no terminal, envia os vértices e cria pool/sincronia.
    void initVulkan() {
        context_.init(window_);
        swapchain_.create(context_, window_);
        pipeline_.create(context_.device(), swapchain_.format());
        swapchain_.createFramebuffers(context_.device(), pipeline_.renderPass());

        const SceneComposer scene = SceneComposer::createDefaultScene(visibilityRule_);
        scene.printLayerSummary(std::cout, visibilityRule_);
        vertexBuffer_.upload(context_, scene.buildAllVertices());

        createCommandPoolAndBuffers();
        createSyncObjects();
    }

    // Cria o pool de comandos gráficos e aloca 1 Command Buffer por frame em voo.
    // Para que serve: permitir regravar comandos a cada quadro sem alocações repetidas.
    // Como funciona: usa `VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT` para
    //   permitir `vkResetCommandBuffer()` individual antes de cada gravação.
    void createCommandPoolAndBuffers() {
        VkCommandPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        poolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        poolInfo.queueFamilyIndex = context_.queueFamilies().graphics;

        vkCheck(vkCreateCommandPool(context_.device(), &poolInfo, nullptr, &commandPool_),
                "vkCreateCommandPool");

        commandBuffers_.resize(kMaxFramesInFlight);
        VkCommandBufferAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        allocInfo.commandPool = commandPool_;
        allocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        allocInfo.commandBufferCount = static_cast<uint32_t>(commandBuffers_.size());

        vkCheck(vkAllocateCommandBuffers(context_.device(), &allocInfo, commandBuffers_.data()),
                "vkAllocateCommandBuffers");
    }

    // Cria semáforos (sincronização GPU<->GPU) e fences (sincronização CPU<->GPU).
    // Para que serve: evitar condições de corrida entre aquisição, desenho e exibição.
    // Como funciona: cria `kMaxFramesInFlight` pares de semáforos e fences já
    //   inicializadas como sinalizadas (`VK_FENCE_CREATE_SIGNALED_BIT`) para não
    //   travar o primeiro quadro.
    void createSyncObjects() {
        imageAvailableSemaphores_.resize(kMaxFramesInFlight);
        renderFinishedSemaphores_.resize(kMaxFramesInFlight);
        inFlightFences_.resize(kMaxFramesInFlight);

        VkSemaphoreCreateInfo semInfo{};
        semInfo.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;

        VkFenceCreateInfo fenceInfo{};
        fenceInfo.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fenceInfo.flags = VK_FENCE_CREATE_SIGNALED_BIT;

        for (int i = 0; i < kMaxFramesInFlight; ++i) {
            vkCheck(vkCreateSemaphore(context_.device(), &semInfo, nullptr, &imageAvailableSemaphores_[i]),
                    "vkCreateSemaphore(imageAvailable)");
            vkCheck(vkCreateSemaphore(context_.device(), &semInfo, nullptr, &renderFinishedSemaphores_[i]),
                    "vkCreateSemaphore(renderFinished)");
            vkCheck(vkCreateFence(context_.device(), &fenceInfo, nullptr, &inFlightFences_[i]),
                    "vkCreateFence");
        }
    }

    // Grava os comandos de renderização de um quadro no Command Buffer.
    // Para que serve: instruir a GPU sobre como limpar o fundo e desenhar a cena.
    // Como funciona: inicia o RenderPass com `visibilityRule_.clearColor()`,
    //   vincula o Graphics Pipeline, atualiza Viewport/Scissor e a Push Constant
    //   calculada por `AspectRatioRule`, vincula o VertexBuffer e dispara um
    //   único `vkCmdDraw()` que desenha primeiro o triângulo e depois a letra "J".
    void recordCommandBuffer(VkCommandBuffer cmd, uint32_t imageIndex) {
        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;

        vkCheck(vkBeginCommandBuffer(cmd, &beginInfo), "vkBeginCommandBuffer");

        const auto& bg = visibilityRule_.clearColor();
        std::array<VkClearValue, 2> clearValues{};
        clearValues[0].color = {{bg[0], bg[1], bg[2], bg[3]}};
        clearValues[1].depthStencil = {1.0f, 0};

        const VkExtent2D extent = swapchain_.extent();
        VkRenderPassBeginInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpInfo.renderPass = pipeline_.renderPass();
        rpInfo.framebuffer = swapchain_.framebuffer(imageIndex);
        rpInfo.renderArea.offset = {0, 0};
        rpInfo.renderArea.extent = extent;
        rpInfo.clearValueCount = static_cast<uint32_t>(clearValues.size());
        rpInfo.pClearValues = clearValues.data();

        vkCmdBeginRenderPass(cmd, &rpInfo, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());

        const VkBuffer buffers[] = {vertexBuffer_.handle()};
        const VkDeviceSize offsets[] = {0};
        vkCmdBindVertexBuffers(cmd, 0, 1, buffers, offsets);

        const uint32_t mainW = (extent.width * 70) / 100;
        const uint32_t sideW = extent.width - mainW;
        const uint32_t sideH = extent.height / 4;

        struct SubView {
            int32_t x, y;
            uint32_t w, h;
            float yaw, pitch, zoom;
        };
        const std::array<SubView, 5> views = {{
            {0, 0, mainW, extent.height, window_.yaw(), window_.pitch(), window_.zoom()},
            {static_cast<int32_t>(mainW), static_cast<int32_t>(sideH * 0), sideW, sideH,  window_.yaw() + 0.80f, window_.pitch() + 0.00f, window_.zoom()},
            {static_cast<int32_t>(mainW), static_cast<int32_t>(sideH * 1), sideW, sideH,  window_.yaw() + 1.57f, window_.pitch() + 0.10f, window_.zoom()},
            {static_cast<int32_t>(mainW), static_cast<int32_t>(sideH * 2), sideW, sideH,  window_.yaw() + 3.14f, window_.pitch() + 0.15f, window_.zoom()},
            {static_cast<int32_t>(mainW), static_cast<int32_t>(sideH * 3), sideW, extent.height - sideH * 3, window_.yaw() - 0.70f, window_.pitch() + 0.60f, window_.zoom()}
        }};

        for (size_t vi = 0; vi < views.size(); ++vi) {
            const auto& v = views[vi];
            if (v.w == 0 || v.h == 0) continue;
            VkViewport viewport{};
            viewport.x = static_cast<float>(v.x);
            viewport.y = static_cast<float>(v.y);
            viewport.width = static_cast<float>(v.w);
            viewport.height = static_cast<float>(v.h);
            viewport.minDepth = 0.0f;
            viewport.maxDepth = 1.0f;
            vkCmdSetViewport(cmd, 0, 1, &viewport);

            VkRect2D scissor{{v.x, v.y}, {v.w, v.h}};
            vkCmdSetScissor(cmd, 0, 1, &scissor);

            const AspectRatioRule aspectRule(VkExtent2D{v.w, v.h});
            const auto mvp = aspectRule.buildMvp(v.yaw, v.pitch, v.zoom);
            vkCmdPushConstants(cmd, pipeline_.layout(), VK_SHADER_STAGE_VERTEX_BIT,
                               0, AspectRatioRule::sizeBytes(), mvp.data());

            vkCmdDraw(cmd, legendStartVertex_ > 0 ? legendStartVertex_ : vertexBuffer_.vertexCount(), 1, 0, 0);
            const auto [legOffset, legCount] = legendRanges_[vi];
            if (legCount > 0 && legOffset + legCount <= vertexBuffer_.vertexCount()) {
                const auto legendMvp = aspectRule.buildMvp(window_.yaw(), window_.pitch(), window_.zoom());
                vkCmdPushConstants(cmd, pipeline_.layout(),
                                   VK_SHADER_STAGE_VERTEX_BIT, 0, AspectRatioRule::sizeBytes(), legendMvp.data());
                vkCmdDraw(cmd, legCount, 1, legOffset, 0);
            }
        }

        vkCmdEndRenderPass(cmd);
        vkCheck(vkEndCommandBuffer(cmd), "vkEndCommandBuffer");
    }

    // Executa um ciclo completo de aquisição, gravação, envio e apresentação de quadro.
    // Para que serve: produzir e exibir 1 quadro na janela em tempo real.
    // Como funciona: aguarda a Fence do slot atual, adquire a próxima imagem da
    //   Swapchain, regrava o Command Buffer, submete na fila gráfica e apresenta
    //   na fila de apresentação, tratando redimensionamento (`OUT_OF_DATE` / `SUBOPTIMAL`).
    void drawFrame() {
        VkDevice device = context_.device();
        vkWaitForFences(device, 1, &inFlightFences_[currentFrame_], VK_TRUE, UINT64_MAX);

        uint32_t imageIndex = 0;
        VkResult result = vkAcquireNextImageKHR(
            device,
            swapchain_.handle(),
            UINT64_MAX,
            imageAvailableSemaphores_[currentFrame_],
            VK_NULL_HANDLE,
            &imageIndex);

        if (result == VK_ERROR_OUT_OF_DATE_KHR) {
            swapchain_.recreate(context_, window_, pipeline_.renderPass());
            return;
        }
        if (result != VK_SUCCESS && result != VK_SUBOPTIMAL_KHR) {
            throw std::runtime_error("Falha ao adquirir imagem da Swapchain.");
        }

        vkResetFences(device, 1, &inFlightFences_[currentFrame_]);

        VkCommandBuffer cmd = commandBuffers_[currentFrame_];
        vkResetCommandBuffer(cmd, 0);
        recordCommandBuffer(cmd, imageIndex);

        VkSemaphore waitSemaphores[] = {imageAvailableSemaphores_[currentFrame_]};
        VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
        VkSemaphore signalSemaphores[] = {renderFinishedSemaphores_[currentFrame_]};

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = waitSemaphores;
        submitInfo.pWaitDstStageMask = waitStages;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = signalSemaphores;

        vkCheck(vkQueueSubmit(context_.graphicsQueue(), 1, &submitInfo, inFlightFences_[currentFrame_]),
                "vkQueueSubmit");

        VkSwapchainKHR swapchains[] = {swapchain_.handle()};
        VkPresentInfoKHR presentInfo{};
        presentInfo.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = signalSemaphores;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = swapchains;
        presentInfo.pImageIndices = &imageIndex;

        result = vkQueuePresentKHR(context_.presentQueue(), &presentInfo);
        if (result == VK_ERROR_OUT_OF_DATE_KHR || result == VK_SUBOPTIMAL_KHR || window_.consumeResized()) {
            swapchain_.recreate(context_, window_, pipeline_.renderPass());
        } else if (result != VK_SUCCESS) {
            throw std::runtime_error("Falha ao apresentar imagem na janela.");
        }

        currentFrame_ = (currentFrame_ + 1) % kMaxFramesInFlight;
    }

    // Loop contínuo em tempo real enquanto o usuário não solicitar fechamento.
    // Para que serve: manter a renderização ativa e a janela responsiva.
    // Como funciona: processa eventos X11 e desenha quadros em ciclo até
    //   `window_.shouldClose()` tornar-se verdadeiro; ao sair, espera a GPU terminar.
    void mainLoop() {
        float prevYaw = -999.0f;
        float prevPitch = -999.0f;
        float prevZoom = -999.0f;

        while (!window_.shouldClose()) {
            window_.pollEvents();

            // [VERIFICAÇÃO OCLUSÃO REALTIME - SEM Z-BUFFER]
            // Vértice A escolhido da Letra V: ápice inferior A = (0.20, 0.30, 0.15).
            // Cada vez que o usuário gira (yaw/pitch) ou aplica zoom, calculamos a
            // profundidade em espaço de visão (z_view) do Vértice A em relação ao plano
            // do triângulo (z = 0) e imprimimos no terminal se A está NA FRENTE ou ATRÁS.
            const float curYaw = window_.yaw();
            const float curPitch = window_.pitch();
            const float curZoom = window_.zoom();
            if (curYaw != prevYaw || curPitch != prevPitch || curZoom != prevZoom) {
                if (std::abs(curZoom - prevZoom) > 1e-4f) {
                    // [VIEW-ADAPTIVE RENDERING] Recalcula a tesselação NURBS quando o zoom muda.
                    NurbsCurve3D::setViewTolerance(curZoom);
                }
                prevYaw = curYaw;
                prevPitch = curPitch;
                prevZoom = curZoom;

                const float cy = std::cos(curYaw), sy = std::sin(curYaw);
                const float cp = std::cos(curPitch), sp = std::sin(curPitch);
                const float r00 = cy,       r01 = 0.0f, r02 = sy;
                const float r10 = sp * sy,  r11 = cp,   r12 = -sp * cy;
                const float r20 = -cp * sy, r21 = sp,   r22 = cp * cy;
                const float zViewTri = curZoom; // Centro do triângulo em (0, 0, 0)

                // Projeção 2D (NDC) para verificar se cada objeto está fora do triângulo
                const AspectRatioRule aspectRule(VkExtent2D{window_.width(), window_.height()});
                const auto mvp = aspectRule.buildMvp(curYaw, curPitch, curZoom);
                auto project2D = [&](float x, float y, float z) -> std::array<float, 2> {
                    const float cx = mvp[0]*x + mvp[4]*y + mvp[8]*z  + mvp[12];
                    const float cy = mvp[1]*x + mvp[5]*y + mvp[9]*z  + mvp[13];
                    const float cw = mvp[3]*x + mvp[7]*y + mvp[11]*z + mvp[15];
                    const float invW = (std::abs(cw) > 1e-6f) ? (1.0f / cw) : 1.0f;
                    return {cx * invW, cy * invW};
                };
                const auto pT0 = project2D( 0.00f, -0.68f, 0.0f);
                const auto pT1 = project2D( 0.75f,  0.62f, 0.0f);
                const auto pT2 = project2D(-0.75f,  0.62f, 0.0f);
                auto edgeSign = [](const std::array<float, 2>& a, const std::array<float, 2>& b, const std::array<float, 2>& c) {
                    return (c[0] - a[0]) * (b[1] - a[1]) - (c[1] - a[1]) * (b[0] - a[0]);
                };

                struct NprObjectPoint {
                    const char* name;
                    float x, y, z;
                    float legendVx, legendVy;
                };
                const std::array<NprObjectPoint, 2> objects = {{
                    {"Letra J", -0.19f, 0.05f, 0.15f, -0.36f, -0.32f},
                    {"Letra V",  0.20f, 0.30f, 0.15f, -0.22f, -0.32f}
                }};

                auto updatedVertices = SceneComposer::createDefaultScene(visibilityRule_).buildAllVertices();
                legendStartVertex_ = static_cast<uint32_t>(updatedVertices.size());

                auto appendLegendCircle = [&](float vx, float vy, float radius,
                                              float r, float g, float b, float a = 1.0f,
                                              int segments = 24) {
                    constexpr float kTwoPi = 6.28318530718f;
                    const float dz = 0.0f; // kVz == curZoom: escala apenas com o zoom, sem girar com o mouse
                    auto toWorld = [&](float px, float py) -> std::array<float, 3> {
                        return {
                            r00 * px + r10 * py + r20 * dz,
                            r01 * px + r11 * py + r21 * dz,
                            r02 * px + r12 * py + r22 * dz
                        };
                    };
                    const auto c = toWorld(vx, vy);
                    for (int i = 0; i < segments; ++i) {
                        const float a0 = kTwoPi * static_cast<float>(i) / static_cast<float>(segments);
                        const float a1 = kTwoPi * static_cast<float>(i + 1) / static_cast<float>(segments);
                        const auto p0 = toWorld(vx + radius * std::cos(a0), vy + radius * std::sin(a0));
                        const auto p1 = toWorld(vx + radius * std::cos(a1), vy + radius * std::sin(a1));
                        updatedVertices.push_back(Vertex{c[0], c[1], c[2], r, g, b, a});
                        updatedVertices.push_back(Vertex{p0[0], p0[1], p0[2], r, g, b, a});
                        updatedVertices.push_back(Vertex{p1[0], p1[1], p1[2], r, g, b, a});
                    }
                };

                struct ViewAngles { float yaw, pitch, zoom; };
                const std::array<ViewAngles, 5> viewAngles = {{
                    {curYaw,         curPitch,         curZoom},
                    {curYaw + 0.80f, curPitch + 0.00f, curZoom},
                    {curYaw + 1.57f, curPitch + 0.10f, curZoom},
                    {curYaw + 3.14f, curPitch + 0.15f, curZoom},
                    {curYaw - 0.70f, curPitch + 0.60f, curZoom}
                }};

                for (size_t vi = 0; vi < viewAngles.size(); ++vi) {
                    const uint32_t startIdx = static_cast<uint32_t>(updatedVertices.size());
                    const auto& va = viewAngles[vi];
                    const float vcy = std::cos(va.yaw), vsy = std::sin(va.yaw);
                    const float vcp = std::cos(va.pitch), vsp = std::sin(va.pitch);
                    const float vr20 = -vcp * vsy, vr21 = vsp, vr22 = vcp * vcy;
                    const float vzTri = va.zoom;
                    const auto vMvp = aspectRule.buildMvp(va.yaw, va.pitch, va.zoom);
                    auto vProject2D = [&](float x, float y, float z) -> std::array<float, 2> {
                        const float cx = vMvp[0]*x + vMvp[4]*y + vMvp[8]*z  + vMvp[12];
                        const float cy2 = vMvp[1]*x + vMvp[5]*y + vMvp[9]*z  + vMvp[13];
                        const float cw = vMvp[3]*x + vMvp[7]*y + vMvp[11]*z + vMvp[15];
                        const float invW = (std::abs(cw) > 1e-6f) ? (1.0f / cw) : 1.0f;
                        return {cx * invW, cy2 * invW};
                    };
                    const auto vpT0 = vProject2D( 0.00f, -0.68f, 0.0f);
                    const auto vpT1 = vProject2D( 0.75f,  0.62f, 0.0f);
                    const auto vpT2 = vProject2D(-0.75f,  0.62f, 0.0f);

                    for (const auto& obj : objects) {
                        const float zViewObj = vr20 * obj.x + vr21 * obj.y + vr22 * obj.z + va.zoom;
                        const auto pObj = vProject2D(obj.x, obj.y, obj.z);
                        const float d0 = edgeSign(vpT0, vpT1, pObj);
                        const float d1 = edgeSign(vpT1, vpT2, pObj);
                        const float d2 = edgeSign(vpT2, vpT0, pObj);
                        const bool insideTri = ((d0 >= 0.0f && d1 >= 0.0f && d2 >= 0.0f) ||
                                                (d0 <= 0.0f && d1 <= 0.0f && d2 <= 0.0f)) &&
                                               (std::abs(d0) + std::abs(d1) + std::abs(d2) > 1e-5f);

                        if (!insideTri) {
                            appendLegendCircle(obj.legendVx, obj.legendVy, 0.018f, 0.65f, 0.65f, 0.65f, 1.0f);
                            if (vi == 0) std::cout << "[NPR] " << obj.name << ": FORA (ponto cinza)\n";
                        } else if (zViewObj < vzTri) {
                            appendLegendCircle(obj.legendVx, obj.legendVy, 0.042f, 0.10f, 0.95f, 0.25f, 1.0f);
                            if (vi == 0) std::cout << "[NPR] " << obj.name << ": NA FRENTE (circulo maior verde)\n";
                        } else {
                            appendLegendCircle(obj.legendVx, obj.legendVy, 0.018f, 0.95f, 0.15f, 0.15f, 1.0f);
                            if (vi == 0) std::cout << "[NPR] " << obj.name << ": ATRAS (ponto vermelho)\n";
                        }
                    }
                    legendRanges_[vi] = {startIdx, static_cast<uint32_t>(updatedVertices.size()) - startIdx};
                }

                vkDeviceWaitIdle(context_.device());
                vertexBuffer_.cleanup(context_.device());
                vertexBuffer_.upload(context_, updatedVertices);
                window_.setTitle("hello-npr | Verde=Frente | Vermelho=Atras | Cinza=Fora");
            }
            if (window_.shouldClose()) {
                break;
            }
            drawFrame();
        }
        vkDeviceWaitIdle(context_.device());
    }

    // Salva a imagem atual da swapchain em formato PPM (P6) no disco.
    void saveSwapchainImageToPPM(uint32_t imageIndex, const std::string& filename) {
        const VkExtent2D extent = swapchain_.extent();
        const VkDeviceSize imageSize = static_cast<VkDeviceSize>(extent.width) * extent.height * 4;

        VkBuffer stagingBuffer = VK_NULL_HANDLE;
        VkDeviceMemory stagingMemory = VK_NULL_HANDLE;

        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size = imageSize;
        bufInfo.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
        if (vkCreateBuffer(context_.device(), &bufInfo, nullptr, &stagingBuffer) != VK_SUCCESS) {
            throw std::runtime_error("Falha ao criar staging buffer para viewprint");
        }

        VkMemoryRequirements memReq{};
        vkGetBufferMemoryRequirements(context_.device(), stagingBuffer, &memReq);

        VkPhysicalDeviceMemoryProperties memProps{};
        vkGetPhysicalDeviceMemoryProperties(context_.physicalDevice(), &memProps);
        uint32_t memTypeIndex = UINT32_MAX;
        const VkMemoryPropertyFlags reqProps =
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
        for (uint32_t i = 0; i < memProps.memoryTypeCount; ++i) {
            if ((memReq.memoryTypeBits & (1u << i)) &&
                (memProps.memoryTypes[i].propertyFlags & reqProps) == reqProps) {
                memTypeIndex = i;
                break;
            }
        }
        if (memTypeIndex == UINT32_MAX) {
            throw std::runtime_error("Falha ao encontrar tipo de memória para viewprint");
        }

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReq.size;
        allocInfo.memoryTypeIndex = memTypeIndex;
        if (vkAllocateMemory(context_.device(), &allocInfo, nullptr, &stagingMemory) != VK_SUCCESS ||
            vkBindBufferMemory(context_.device(), stagingBuffer, stagingMemory, 0) != VK_SUCCESS) {
            throw std::runtime_error("Falha ao alocar/vincular memória para viewprint");
        }

        VkCommandBufferAllocateInfo cmdAlloc{};
        cmdAlloc.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cmdAlloc.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmdAlloc.commandPool = commandPool_;
        cmdAlloc.commandBufferCount = 1;

        VkCommandBuffer cmd = VK_NULL_HANDLE;
        if (vkAllocateCommandBuffers(context_.device(), &cmdAlloc, &cmd) != VK_SUCCESS) {
            throw std::runtime_error("Falha ao alocar command buffer para viewprint");
        }

        VkCommandBufferBeginInfo beginInfo{};
        beginInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        beginInfo.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cmd, &beginInfo);

        VkImage srcImage = swapchain_.image(imageIndex);

        VkImageMemoryBarrier toTransfer{};
        toTransfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        toTransfer.oldLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toTransfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toTransfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        toTransfer.image = srcImage;
        toTransfer.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        toTransfer.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT;
        toTransfer.dstAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT,
                             VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &toTransfer);

        VkBufferImageCopy region{};
        region.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        region.imageExtent = {extent.width, extent.height, 1};
        vkCmdCopyImageToBuffer(cmd, srcImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, stagingBuffer, 1, &region);

        VkImageMemoryBarrier toPresent = toTransfer;
        toPresent.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        toPresent.newLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
        toPresent.srcAccessMask = VK_ACCESS_TRANSFER_READ_BIT;
        toPresent.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT;
        vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT,
                             VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, 0, 0, nullptr, 0, nullptr, 1, &toPresent);

        vkEndCommandBuffer(cmd);

        VkSubmitInfo submitInfo{};
        submitInfo.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &cmd;
        vkQueueSubmit(context_.graphicsQueue(), 1, &submitInfo, VK_NULL_HANDLE);
        vkQueueWaitIdle(context_.graphicsQueue());

        vkFreeCommandBuffers(context_.device(), commandPool_, 1, &cmd);

        void* data = nullptr;
        vkMapMemory(context_.device(), stagingMemory, 0, imageSize, 0, &data);
        const auto* pixels = static_cast<const uint8_t*>(data);

        std::ofstream out(filename, std::ios::binary);
        out << "P6\n" << extent.width << " " << extent.height << "\n255\n";
        std::vector<uint8_t> rgbRow(extent.width * 3);
        for (uint32_t y = 0; y < extent.height; ++y) {
            for (uint32_t x = 0; x < extent.width; ++x) {
                const size_t idx = (static_cast<size_t>(y) * extent.width + x) * 4;
                rgbRow[x * 3 + 0] = pixels[idx + 2]; // R (de BGRA)
                rgbRow[x * 3 + 1] = pixels[idx + 1]; // G
                rgbRow[x * 3 + 2] = pixels[idx + 0]; // B
            }
            out.write(reinterpret_cast<const char*>(rgbRow.data()), static_cast<std::streamsize>(rgbRow.size()));
        }
        out.close();

        vkUnmapMemory(context_.device(), stagingMemory);
        vkDestroyBuffer(context_.device(), stagingBuffer, nullptr);
        vkFreeMemory(context_.device(), stagingMemory, nullptr);
    }

    // Renderiza e salva 4 viewprints em ângulos diferentes na pasta "viewprints/".
    void captureViewprints() {
        std::filesystem::create_directories("viewprints");

        struct ViewPose {
            const char* filename;
            float yaw;
            float pitch;
            float zoom;
        };
        const std::array<ViewPose, 4> poses = {{
            {"viewprints/viewprint_1_frente.ppm",        0.00f,  0.00f, 3.0f},
            {"viewprints/viewprint_2_lado.ppm",          1.20f,  0.10f, 3.0f},
            {"viewprints/viewprint_3_tras.ppm",          3.14f,  0.15f, 3.0f},
            {"viewprints/viewprint_4_diagonal_topo.ppm", -0.70f, 0.60f, 3.0f}
        }};

        for (const auto& pose : poses) {
            NurbsCurve3D::setViewTolerance(pose.zoom);
            const float cy = std::cos(pose.yaw), sy = std::sin(pose.yaw);
            const float cp = std::cos(pose.pitch), sp = std::sin(pose.pitch);
            const float r00 = cy,       r01 = 0.0f, r02 = sy;
            const float r10 = sp * sy,  r11 = cp,   r12 = -sp * cy;
            const float r20 = -cp * sy, r21 = sp,   r22 = cp * cy;
            const float zViewTri = pose.zoom;

            const AspectRatioRule aspectRule(VkExtent2D{window_.width(), window_.height()});
            const auto mvp = aspectRule.buildMvp(pose.yaw, pose.pitch, pose.zoom);
            auto project2D = [&](float x, float y, float z) -> std::array<float, 2> {
                const float cx = mvp[0]*x + mvp[4]*y + mvp[8]*z  + mvp[12];
                const float cy2 = mvp[1]*x + mvp[5]*y + mvp[9]*z  + mvp[13];
                const float cw = mvp[3]*x + mvp[7]*y + mvp[11]*z + mvp[15];
                const float invW = (std::abs(cw) > 1e-6f) ? (1.0f / cw) : 1.0f;
                return {cx * invW, cy2 * invW};
            };
            const auto pT0 = project2D( 0.00f, -0.68f, 0.0f);
            const auto pT1 = project2D( 0.75f,  0.62f, 0.0f);
            const auto pT2 = project2D(-0.75f,  0.62f, 0.0f);
            auto edgeSign = [](const std::array<float, 2>& a, const std::array<float, 2>& b, const std::array<float, 2>& c) {
                return (c[0] - a[0]) * (b[1] - a[1]) - (c[1] - a[1]) * (b[0] - a[0]);
            };

            auto updatedVertices = SceneComposer::createDefaultScene(visibilityRule_).buildAllVertices();
            auto appendLegendCircle = [&](float vx, float vy, float radius, float r, float g, float b) {
                constexpr float kTwoPi = 6.28318530718f;
                constexpr float kVz = 1.0f;
                const float dz = kVz - pose.zoom;
                auto toWorld = [&](float px, float py) -> std::array<float, 3> {
                    return {r00 * px + r10 * py + r20 * dz, r01 * px + r11 * py + r21 * dz, r02 * px + r12 * py + r22 * dz};
                };
                const auto c = toWorld(vx, vy);
                for (int i = 0; i < 24; ++i) {
                    const float a0 = kTwoPi * static_cast<float>(i) / 24.0f;
                    const float a1 = kTwoPi * static_cast<float>(i + 1) / 24.0f;
                    const auto p0 = toWorld(vx + radius * std::cos(a0), vy + radius * std::sin(a0));
                    const auto p1 = toWorld(vx + radius * std::cos(a1), vy + radius * std::sin(a1));
                    updatedVertices.push_back(Vertex{c[0], c[1], c[2], r, g, b, 1.0f});
                    updatedVertices.push_back(Vertex{p0[0], p0[1], p0[2], r, g, b, 1.0f});
                    updatedVertices.push_back(Vertex{p1[0], p1[1], p1[2], r, g, b, 1.0f});
                }
            };

            struct NprObj { float x, y, z, lx, ly; };
            const std::array<NprObj, 2> objs = {{{-0.19f, 0.05f, 0.15f, -0.36f, -0.32f}, {0.20f, 0.30f, 0.15f, -0.24f, -0.32f}}};
            for (const auto& obj : objs) {
                const float zViewObj = r20 * obj.x + r21 * obj.y + r22 * obj.z + pose.zoom;
                const auto pObj = project2D(obj.x, obj.y, obj.z);
                const float d0 = edgeSign(pT0, pT1, pObj);
                const float d1 = edgeSign(pT1, pT2, pObj);
                const float d2 = edgeSign(pT2, pT0, pObj);
                const bool inside = ((d0 >= 0.0f && d1 >= 0.0f && d2 >= 0.0f) || (d0 <= 0.0f && d1 <= 0.0f && d2 <= 0.0f)) &&
                                    (std::abs(d0) + std::abs(d1) + std::abs(d2) > 1e-5f);
                if (!inside) appendLegendCircle(obj.lx, obj.ly, 0.012f, 0.60f, 0.60f, 0.60f);
                else if (zViewObj < zViewTri) appendLegendCircle(obj.lx, obj.ly, 0.035f, 0.10f, 0.90f, 0.20f);
                else appendLegendCircle(obj.lx, obj.ly, 0.012f, 0.95f, 0.15f, 0.15f);
            }

            vkDeviceWaitIdle(context_.device());
            vertexBuffer_.cleanup(context_.device());
            vertexBuffer_.upload(context_, updatedVertices);

            vkWaitForFences(context_.device(), 1, &inFlightFences_[currentFrame_], VK_TRUE, UINT64_MAX);
            uint32_t imageIndex = 0;
            vkAcquireNextImageKHR(context_.device(), swapchain_.handle(), UINT64_MAX,
                                  imageAvailableSemaphores_[currentFrame_], VK_NULL_HANDLE, &imageIndex);
            vkResetFences(context_.device(), 1, &inFlightFences_[currentFrame_]);
            vkResetCommandBuffer(commandBuffers_[currentFrame_], 0);

            // Grava command buffer com a pose específica
            VkCommandBufferBeginInfo bi{};
            bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
            vkBeginCommandBuffer(commandBuffers_[currentFrame_], &bi);
            VkRenderPassBeginInfo rpi{};
            rpi.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
            rpi.renderPass = pipeline_.renderPass();
            rpi.framebuffer = swapchain_.framebuffer(imageIndex);
            rpi.renderArea.extent = swapchain_.extent();
            std::array<VkClearValue, 2> clears{};
            clears[0].color = {{0.05f, 0.06f, 0.09f, 1.0f}};
            clears[1].depthStencil = {1.0f, 0};
            rpi.clearValueCount = static_cast<uint32_t>(clears.size());
            rpi.pClearValues = clears.data();
            vkCmdBeginRenderPass(commandBuffers_[currentFrame_], &rpi, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdBindPipeline(commandBuffers_[currentFrame_], VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_.handle());
            vkCmdPushConstants(commandBuffers_[currentFrame_], pipeline_.layout(),
                               VK_SHADER_STAGE_VERTEX_BIT, 0, AspectRatioRule::sizeBytes(), mvp.data());
            VkBuffer bufs[] = {vertexBuffer_.handle()};
            VkDeviceSize offs[] = {0};
            vkCmdBindVertexBuffers(commandBuffers_[currentFrame_], 0, 1, bufs, offs);
            vkCmdDraw(commandBuffers_[currentFrame_], vertexBuffer_.vertexCount(), 1, 0, 0);
            vkCmdEndRenderPass(commandBuffers_[currentFrame_]);
            vkEndCommandBuffer(commandBuffers_[currentFrame_]);

            VkSemaphore waitSems[] = {imageAvailableSemaphores_[currentFrame_]};
            VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT};
            VkSemaphore sigSems[] = {renderFinishedSemaphores_[currentFrame_]};
            VkSubmitInfo si{};
            si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
            si.waitSemaphoreCount = 1;
            si.pWaitSemaphores = waitSems;
            si.pWaitDstStageMask = waitStages;
            si.commandBufferCount = 1;
            si.pCommandBuffers = &commandBuffers_[currentFrame_];
            si.signalSemaphoreCount = 1;
            si.pSignalSemaphores = sigSems;
            vkQueueSubmit(context_.graphicsQueue(), 1, &si, inFlightFences_[currentFrame_]);

            VkPresentInfoKHR pi{};
            pi.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
            pi.waitSemaphoreCount = 1;
            pi.pWaitSemaphores = sigSems;
            VkSwapchainKHR scs[] = {swapchain_.handle()};
            pi.swapchainCount = 1;
            pi.pSwapchains = scs;
            pi.pImageIndices = &imageIndex;
            vkQueuePresentKHR(context_.presentQueue(), &pi);
            vkQueueWaitIdle(context_.presentQueue());

            saveSwapchainImageToPPM(imageIndex, pose.filename);
            std::cout << "[VIEWPRINT] Salvo: " << pose.filename << "\n";
            currentFrame_ = (currentFrame_ + 1) % kMaxFramesInFlight;
        }
    }

    // Libera todos os recursos Vulkan e X11 em ordem segura.
    // Para que serve: encerrar o aplicativo de forma limpa sem vazamentos.
    // Como funciona: destrói Swapchain, objetos de sincronização, CommandPool,
    //   VertexBuffer, GraphicsPipeline, Context e por fim a janela X11.
    void cleanup() {
        VkDevice device = context_.device();
        if (device != VK_NULL_HANDLE) {
            swapchain_.cleanup(device);

            for (int i = 0; i < kMaxFramesInFlight; ++i) {
                if (inFlightFences_[i] != VK_NULL_HANDLE) {
                    vkDestroyFence(device, inFlightFences_[i], nullptr);
                }
                if (renderFinishedSemaphores_[i] != VK_NULL_HANDLE) {
                    vkDestroySemaphore(device, renderFinishedSemaphores_[i], nullptr);
                }
                if (imageAvailableSemaphores_[i] != VK_NULL_HANDLE) {
                    vkDestroySemaphore(device, imageAvailableSemaphores_[i], nullptr);
                }
            }

            if (commandPool_ != VK_NULL_HANDLE) {
                vkDestroyCommandPool(device, commandPool_, nullptr);
                commandPool_ = VK_NULL_HANDLE;
            }

            vertexBuffer_.cleanup(device);
            pipeline_.cleanup(device);
        }

        context_.cleanup();
        window_.destroy();
    }
};

// ----------------------------------------------------------------------------
// Função principal do programa.
// Para que serve: ponto de entrada do executável `hello-trig`.
// Como funciona: instancia `TriangleJApp`, executa `app.run()` e captura
//   exceções padronizadas para exibir mensagem amigável em `std::cerr`.
// ----------------------------------------------------------------------------
int main() {
    try {
        TriangleJApp app;
        app.run();
    } catch (const std::exception& e) {
        std::cerr << "Erro: " << e.what() << '\n';
        return 1;
    }
    return 0;
}
