# Computacao Grafica 2026/2 (fim de 2026 e inicio 2027 devido a greve)

## Informações gerais
- **Professor** [Ricardo Fabbri, Ph.D](http://rfabbri.github.io)
- **Datas** das avaliações teóricas
    - P1: 16/12/2026
    - P2: 7/4/2027
- **Repositorio** principal da disciplina: 
    git clone http://github.com/rfabbri/cg-fabbri-IPRJ-UERJ

## Criterio de Avaliacao

M = 0.4*P + 0.6*T

P = (P1 + P2)/2

T = nota de trabalhos e tarefas

Criterio de medias e prova final padrao UERJ

A maior parte dos trabalhos serao feitos e avaliados na propria aula. Ver
criterio detalhado abaixo.

## Aulas Teoricas

### Livro-texto
- Folley & Van Dam 3a. Edicao (Capa é do filme Ratatouille)
- Real time 3D Graphics (recente)
- Videos e slides isolados conforme descrito para cada aula/tarefa abaixo


- Aula 0 e Aula 1 - ministradas junto com tarefa0 e tarefa1 abaixo

## Aulas Praticas

### Livro-texto
- Referencias vulkan abaixo, secao Onde Apreder
- Ver secao Tarefas abaixo.

## Explicacao sobre este repositorio
Como compilar, etc
ver AGENTS.md
  
## Linguagem
C/C++ com CMake
Python

### Revisao de C, ponteiros, etc.
C/C++ Fabbri Parte 1 https://youtu.be/Gru0DnXWr0g
C/C++ Fabbri Parte 2 https://youtu.be/k0KfKildD-U

## IDE/Ambiente

### IA/LLMs
- Uso de IA será explorado em alguns projetos

### Vulkan

#### Instalando (2026)
- Linux e Mac: 
    - LunarG SDK
    - Tentar sem root

#### Onde aprender
1) Vulkan tutorial (em paralelo 2, vulkan guide)
2) Vulkan guide
3) Mais pratico para game engine: 
    - http://vkguide.dev
    - Sascha Willems’ How to Vulkan in 2026

4) Instalar RenderDoc https://renderdoc.org
    - Instalar usando tarball
    - Debug visual


#### Other resources
    - https://vulkan.org/learn
    - Blender vulkan backend 
        - https://developer.blender.org/docs/features/gpu/vulkan/
        - source/blender/gpu/vulkan

    - Hardware mental model: A Trip Through the Graphics Pipeline (Parts 1–6)
    - Fabian Giesen’s A Trip Through the Graphics Pipeline and 


## Trabalhos


### Envio

Os trabalhos que forem para serem entregues diretamente ao professor devem ser 
enviados para:

rfabbri@iprj...

ATENCAO: subject tem que conter: [cg-iprj]

Porem a maioria das tarefas valendo nota sera semanal e avaliada diretamente
em sala de aula.  Nesse caso:
    - Cada tarefa é dividida em sub-tarefas, denominadas atividades
    - Realizar a tarefa em aula.
        - Cada ativiade tem horário para término
        - A cada término de atividade serão sorteados 2 alunos
            - Se tiverem feito -> ganham bonus de 1 atividade
            - Se nao tiverem feito -> perde o valor de 1 atividade, mas podem
              continar tentando e receberao ajuda direta do professor para terminar
            - Quem nao foi sorteado mantem a nota da atividade normal (conquistada
              por presença).
    - Apos a aula, repetir a tarefa no computaor de casa, caso pertinente
    - Finalizar até 17h de 24nov26 tanto no laboratorio como no computador
      pessoal
    - Na aula seguinte serao sorteados dois alunos, caso nao tiver feito todas
      as aulas anteriores, perde o equivalente `a pontuacao de 1 atividade
    - Ao final do semestre, somam-se as atividades de todas as tarefas e a
      porcentagem de pontos será a nota. Caso exceda 10, por questão de bônus, a
      nota passa para as provas
    - Alunos que ajudarem os demais podem solicitar ao professor um bônus
      equivalente a 1 atividade
    - O mais importante é comparecer às aulas e realizar as provas teóricas,
      sendo aceita falta justificativa oficiada conforme regras da UERJ

### Detalhes, Data de Entrega, etc

A informação de qual tarefa foi passada em que dia pode ser encontrada na secao
Tarefas abaixo, bem como informacoes complementares na pasta correspondeente em
aulas/, quando disponivel. No entanto, é
responsabilidade do aluno comparecer às aulas e ficar atento aos e-mails ou se
inteirar com os colegas que compareceram. Chegar a uma aula sem ter se inteirado
da aula anterior quase sempre irá incorrer na falta de compreensão e perda de
nota em atividades. Sorteio sera feito no inicio de cada aula e, caso o aluno
nao tiver feito a atividade anterior, perde o ponto referente a 1 atividade.
Esta perda de pontos sera cumulativa. Os sorteados, caso tenham feito, iniciam o
dia com 1 ponto a mais de atividade.


### Tarefa e Aula 1 qua18nov26: contas, repo git, intro ao pipeline grafico

- Obrigatório finalizar até 17h da véspera da próxima aula.

#### Enunciado

Fazer tanto para o computador usado no LAB,
como para seu computador pessoal, caso sejam diferentes:

1.1) criar uma conta github até a mesma data, caso ainda não tenha
1.2) fazer fork do repositorio da disciplina (link no inicio deste arquivo)
1.3) adicionar arquivo hello.cpp manualmente
1.4) submeter a mudanca para seu github pessoal
1.5) realizar um pull request para o hello.cpp apenas a titulo de exeercicio

Teoria: Estudar pipeline geral
- Saber: O que é um shader
    - Tipos de shader (visao geral apenas)
- O que faz uma GPU
    Calculos SIMD
    Otimizada para Modelo -> imagem 2D
    Mas tambem proposito geral: Dados massivos -> Dados massivos onde o
    processamento é repetitivo com poucas decisoes isoladas
- Diferença entre Fixed Function pipeline e Compute Pipeline
- Dierença entre rasterização e ray-tracing
- Otimizada para triangulos, por padrao:
    Modelo -> triangulos -> transformacoes -> rasterizacao/oclusao/z-buffer/cor -> imagem 2D
- Fonte:
    Quadro do professor

#### Diario de aula
- Foram feitos todos os passos acima
- Foi dada a teoria inicial conforme acima
- Criterio de avaliacao foi discutido

### Tarefa e Aula 2 qua25nov26: hello Vulkan CLI & hardware GPU 1

#### Plano

2.0) git pull no repo da disciplina
2.1) Instalar Vulkan SDK
2.2) Testar Vulkan SDK rodando vkcube
2.3) Compilar hello

Teoria
- Pipeline lógico padrão baseado em triângulos (foi passada a base referencia AMD e uma ideia de como mapeia para outras marcas)
    - Como as GPUs evoluiram de hardware grafico altamente elaborado 
        - Exemplo Reality Co-Processor / SGI RCP usado no Nintendo Ultra 64, anos 90
        - Placas atuais sao em boa parte simplificacoes para processamento massivo e barato
- Pipeline hardware parão: apenas foi falado por cima
    - Pipeline voltado a execucao de comandos e shaders
- Saber termos tecnicos (1 frase de definicao por termo): 
    - Buffer (no contexto de GPU)
    - Framebuffers
    - Textures
- Fonte:
    - Slides e video: "All the pipelines - journey through the GPU" - Lou Kramer, AMD (youtube)
        - Foram cobertos slides iniciais, antes do pipeline de hardware
    - Complementar com outras arquiteturas

#### Para proxima aula
- Aos que nao fizeram: completar os passos no computador pessoal e no lab

#### Diario de aula
- Foi instalado vulkan SDK em varios computaores, sem necessidade de senha de
  root, baixando-se e instalando renomeando o pacote da SDK para ~/vulkan
- Antes de se executar o ccmake e make, roda-se o setup da seguinte forma
    . ~/.vulkan/versao/setup*sh
- Passos acima que foram realizados
    - Atualizar repo
    - Compilar usando cmake, observar se pede vulkan
    - Se pedir vulkan, instlar SDK da LunarG
        - testar rodando vkcube
        - Recompilar
        - rodar ./hello e repoortar qual a placa de video detectada
- Teoria ministrada nos 40min finais de aula conforme acima
- Alem dos slides acima, foi adotado o livro principal: Folley & Van Dam 3a. ed.

#### Para proxima aula
- Aos que nao fizeram: completar os passos no computador pessoal e no lab
- Praticar Git
    - http://wiki.nosdigitais.teia.org.br/GIT
    - se estiver fora do ar, usar web archive
- Praticar Linux / linha de comando (Obrigatorio)
    - http://wiki.nosdigitais.teia.org.br/LUPE
    - se estiver fora do ar, usar web archive
- Pre-assistir ao video da AMD acima

### Tarefa e Aula 3 sex27nov26: primeiro shader
#### Plano
- Objetivo: uso da IA/LLM e primeiro shader

3.0) Certificar-se que . ~/.vulkan/versao/setup*sh esta no ~/.bash_profile
3.1) Certificar-se que vkcube e hello realmente estao rodando
3.2) Clicar em Watch no repositorio no Github.com para saber atualizacoes
3.3) Conta de estudante do google gemini ou IA de sua preferencia.
3.4) Testar/Instalar o agy (Google Antigravity) na sua máquina pessoal, que foi o
assistente de programação eleito/justificado em aula.
3.5) Solicite ao LLM/IA para escrever um programa hello-sum.cpp em Vulkan que
     soma usando a GPU o valor 2.0 a todos os valores de um buffer de 4 floats
     declarado na CPU. Reporte o tipo de shader proposto pela IA.

Teoria
- Continuar a assitir ao video da AMD/Lou Kramer "All the pipelines - journey
  through the GPU" - Lou Kramer, AMD (youtube)por conta propria. 
- Professor contextualizou ao final da aula e complementou dizendo com o cores
  de raytracing sao usados (nao cobertos no video, complementado nas proximas
  aulas). O video da AMD cobre apenas o basico.

#### Diario de aula

- Os alunos conseguiram instalar Google Antigravity nos computadores do LAB
- Foram usadas contas @gmail e o tier gratuito foi o suficiente para as tarefas
  do lab
- A maioria dos alunos geraram um shader em GLSL e para alguns a IA/AGY/Gemini
  gerou um bytecode SPIR-V

### Tarefa e Aula 4 qua02dez26: Hello Specs & hardware GPU 3

#### Plano
Objetivos
- Aprofundamento do hardware da GPU
- Como acessar metricas do hardware a partir do vulkan
- Compreender a sua GPU e CPU
- Continuar a se familiarizar com programacao exploratoria com IA/LLM

4.1) Atualizar repositorio da disciplina:  git pull
4.2) Logar na IA/LLM
4.3) Pesquisar informacoes sobre GPU e CPU via Gogole e/ou IA
    - Integrar o resultado no arquivo SPECS.md
    - Garantir que as metricas passadas em aula todas sejam contempladas
4.4) Programa hello-specs.cpp em vulkan para recuperar essas metricas
    Em especial, sobre a GPU:
        - Quantidade (GB) e velocidade (Gbps) da VRAM
        - Quantidade total de unidades SIMD
        - Quantidade total de ALU's de ponto flutuante (SIMD LANES)
        - Velocidade de clock da GPU (GHz)
        - Potencia maxima da GPU (Watts)
    
Teoria
- Continuacao de lousa acerca dos slides e video da AMD: "All the pipelines - journey
  through the GPU" - Lou Kramer, AMD (youtube)
    - Retomando na parte de hardware
    - Conectando com o pipeline logico padrao
    - Traducao dos termos para Nvidia e Intel graphics
        - Exemplo: waves vs warps
    - SIMT: 
        - Banco de SIMDs
        - Esconder latencia
        - Banco de registradores
        - Dimensoes do hardware

#### Diario de aula
- Os alunos consguiram fazer o programa
- Houve alguma dificuldade em obter o Gb/s da VRAM ou RAM, e confusao da GHz da
  GPU (core) vs VRAM.

### Tarefa e Aula 5 sex04dez26: Hello Triangle + letra 1D

Objetivos:
- Mostrar algo na tela
- Diferenciar objetos 2D (superficies) de 1D (curvas)
- Posicionar objetos na frente ou atras de forma exploratoria usando IA/LLM
- Organizar prompts LLMs em hierarquia de AGENTS.md
    - Por exemplo, deixar registrados que queremos vulkan 1.4 ou mais recente

5.1) Atualizar repositorio e logar no agente de IA/LLM
5.2) Objetivo: escrever programa hello-triangle.cpp na pasta vk/basics
5.2.1) Resultado: renderiza um triangulo na tela com Vulkan
5.2.2) Resultado: tambem renderizar a primeira letra do seu nome ao lado e
atras do triangulo
5.2.3) Tornar o triangulo transparente para aparecer a letra toda
    OBS: 
        - Opacidade do triagulo deve ser 97% obtendo-se uma linha tenue da parte
        da letra por tras
        - A letra deve ser rederizada no estilo wireframe e *sem area* (apenas
          vertices e arestas). Sem prenchimento.

Teoria
- Continuacao de detalhes de hardware da GPU
    - Menor detalhes sobre SIMD (ja dado na aula passada), maior detalhamento
    das threads de GPU, workgroups/groups/thread blocks, subggroups vs tamanho
    - Complementacao do basico com unidades de arrays sistolicos: TPUs / tensor cores /
      aceleradores de IA / NPU's / Deep learning accelerators / vulkan compute
      matrices
- Importante: Detalhamento de arquitetura de GPU e pipeliene grafico (material
  do professor, detalhando grandemente a apresentacao da AMD e usando termos da
  industria). Cai na P1.
    - Conclusao geral: quebra de trabalhos em workgroups, sub-groups, waves/warps, SM's, DCU's,
    - Termos que caem na prova: Termos gerais, termos especificos da NVidia, AMD e Vulkan.
    Nao caem termos da Intel nem da Apple, apesar de terem sido cobertos em aula
    por motivos didaticos e completude.
          
#### Diario de aula
- Todos os alunos conseguiram
- Definimos que provavelmente a melhor toolkit pra GUI seria SDL3
- Dentre outros, hello triangle com vulkan 1.4 e SDL3 ficou aprox 200 linhas,
mas mais adiante faremos um levantamento.
- Foi detalhado o que cai na prova 1 sobre hardware (ver secao Teoria acima) 

### Tarefa e Aula 6 qua09dez26: hello NURBS e occlusao com e sem z-buffer

#### Plano

Objetivos: 
- Aprender sobre view-adaptive rendering
- Aprender basico de tecnicas de calculo de oclusao por z-buffer
- Aprender sobre curvas e superficies
- Adicionar interatividade de manipulacao 3D
- Aprimorar programacao exploratoria com LLMs

6.1) Atualizar repo e garantir que foi feito pull request com resultado de
todas atividades ate o momento
6.2) hello-nurbs.cpp : view-adaptive rendering de curvas
6.2.1) Inicializar hello-nurbs.cpp com copia do hell-triangle.cpp
6.2.2) Adicione a letra V ao lado da sua, usando apenas 3 vertices e 2 arestas
6.2.3) Transforme as letras em curvas (splines). Deixe a IA escolher o tipo de spline
6.2.4) Renderizacao adaptativa
    - Habilite rotacao e zoom na sua GUI
    - Habilite zoom infinito na direcao do mouse
    - Garanta que ao dar zoom, a curva vertice central da letra V nunca fica
      visivelmente poligonal
6.3) hello-occlusion.cpp: oclusao com e sem Z-buffer
    - Escolha um vertice de uma ponta da letra V. Chame esse vertice de A
    - Cada vez que girar ou zoom em tempo real:
        - Imprimir na tela se A aparece na frente, atras ou fora da projecao do triangulo
6.3.1) Versao 1: sem z-Buffer
6.3.2) Versao 2: com z-Buffer
        - solicitar ao LLM/IA que evidencie a secao de codigo que usa o z-buffer
        
Teoria
- Foi passado o conteudo da P1 em detalhes. As questoes serao dividas em:
    40% Hardware da GPU
        - Video AMD
        - Aula / lousa do professor com detalhamentos
    20% Visao geral sobre vulkan
        - Site animado "The Vulkan Kitchen: A Visual Tour of the Graphics Pipeline" 
        https://fremaconsulting.ch/blog/vulkan (a ser detalhado na proxima aula)
        - Video Vulkan Explained: A High-Level Overview https://youtu.be/iMVlz5ZAFy8
    20% Tutorial oficial do Vulkan https://docs.vulkan.org/tutorial/latest/
    20% Entendimento das aulas praticas (tarefas) ate sex11dez26.  Explicar
        codigo gerado nas atividades/tarefas.
    
- Nao houve mais teoria nesse dia. A proxima aula sera basicamente teorica voltada ao
  Vulkan e P1.

#### Diario de aula
- Os alunos conseguiram em sua grande maioria terminar todos os itens,
  aparentemente corretamente
- Para casa: alunos ficaram de enviar pull request com o trabalho das aulas ate
  o momento, antes da proxima aula
- LLM utilizada em geral foi Gemini com CLI Antigravity. Apesar de rapido, as
  contas gratuitas ficam exauridas no final da aula. Alunos criaram multiplas
  contas. Outros alunos recomendaram o Codex da OpenAI como muito parecido com
  antigravity e no momento oferecendo uma quota mais generosa nas contas
  gratuitas

#### Para a proxima aula
- Valendo 1 atividade diaria: Estudar visao geral sobre vulkan (sera feita uma
  questao)
    - Ler o site  "The Vulkan Kitchen: A Visual Tour of the Graphics Pipeline"
      https://fremaconsulting.ch/blog/vulkan
- Enviar pull request para professor das atividades anteriores
    - O nao cumprimento deste item acarretara' na perda na nota equivalente a 1
      dia de atividades
- Fazer tutorial oficial do Vulkan e entendimento do seus codigos ate o momento

### Tarefa e Aula 7 sex11dez26: teoria de vulkan, entendimento de codigo
7.1) Todo aluno deve ter enviado pull-request com as tarefas anteriores.
Caso ainda nao tiver sido feito, sera descontado pontuacao equivalente a 1 aula
7.2) Sera feito um questionario sobre conceitos basicos de Vulkan de acordo com
"Vulkan Kitchen", valendo nota de 1 atividade.
7.3) Sera dado bonus de +1 atividade aos alunos que ja leram sobre tutorial de
vulkan e acertarem pergunta feita pelo professor.
7.4) Incorporar o repositorio do professor que integrou as solucoes ate o
momento com codigo definitivo (Pendencia para P1)
7.5) Assinar o repositorio oficial da disciplina no github (Watch)

Teoria
- Teoria sobe vulkan
    - Visao geral
        - Command processor no resumo de hardware -> SPI -> WGP(DCU/SM)
        - Filas / Queues
            - Cada elemento das filas = Command Buffer
            - Tipos: graphics, compute, transfer, video decode, video encode,
              optical flow accelerator (OFA)
            - Flags e ids de filas
        - Geralmente cada CB atrelado a 1 imagem sendo renderizada
        - Diversos niveis de paralelismo
            - Gerenciado em software, hardware, e/ou meio-termo (driver, firmware)
        - Sincronizacao: Barreiras, Semafaros, Fences: 
            - Quase tudo na GPU executa concorrentemente em varios niveis, a nao
              ser que seja dito o contrario (sincronizacao explicita)
            - GPU-GPU em varios niveis
            - CPU-GPU
        - Swapchain
        - Attachments
        - Estados de um CB
        - Exemplo de um CB para o renderizador de triangulo
        - Pipeline Vulkan
            - Construido e configurado, depois "baked"
            - Bind dentro do CB
        - Frame loop na CPU: wait, acquire, submit, present
        - Renderizacao Dinamica
            - Conceito abstrato de render pass
    - Explicando os codigos vistos ate o momento (Pendencia para P1)

#### Diario de aula
- Reiterado o que caira na P1
- Frisada necessidade de estudar material: 
    - Video AMD
    - Notas de aula do quadro do professor
    - Site animado fremalab (ver acima)
    - Video resumo vulkan
    - Tutorial oficial vulkan da Khronos
    - Etc visto acima
- Em aula foi praticado com alunos exemplos de questoes que podem cair em aula.

## TODO
- abrir ticket de suporte IPRJ (alunos tambem devem): https://atendimento.iprj.uerj.br
    - solicitar softwares ou pacotes
    - qualquer outro problema

- suite de testes (ver TODO em @AGENTS.md)

## See also
- @AGENTS.md for other natural language / LLM instructions
- [Curso anterior](http://wiki.nosdigitais.teia.org.br/CG) (em fase de upgrade)
- Qualquer duvida, o prof. Fabbri se coloca à disposicao para google meet.
