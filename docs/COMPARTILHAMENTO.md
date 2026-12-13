# Compartilhamento — análises e perfis

Planejado para as **F5** (dados de análise) e **F6** (perfis). Nada disto está implementado:
este documento fixa o desenho antes do código, como as decisões de arquitetura fazem em
[`DECISIONS.md`](DECISIONS.md).

A ideia em uma frase: **quem já ouviu uma biblioteca pode poupar o trabalho de quem está
começando** — o BPM e o tom que o Amplia mediu ao tocar podem ser herdados, e o gosto que a
pessoa afinou (humor, mistura, léxico) pode virar um perfil que se empresta a um amigo.

## 1. A chave é a obra, não o arquivo

O caminho (`/home/…/Music/a-ha/2005 - Analogue/01 Celice.mp3`) não sobrevive a mudar de
máquina, e o **hash acústico** responde a outra pergunta: ele diz "é a mesma gravação", e um
rip e um remaster da mesma música dão hashes diferentes. Para compartilhar análise o que
interessa é a **obra**: o mesmo artista, álbum e título, com a mesma duração aproximada.

Consequências, em ordem de importância:

- O dataset tem como chave a **tag normalizada** mais a **duração arredondada**. É o que
  sobrevive a rip, remaster, bitrate e mudança de pasta.
- O **fingerprint** seria só **desempate**, e saiu do planejamento em 27/11 (ver "Funções
  desejadas" no `ROADMAP.md`): quando duas gravações empatam em obra e duração, quem decide é a
  tela de revisão, com a pessoa na frente. A importação não depende dele — a chave de obra mais a
  duração resolvem o caso comum, e o empate fica como pergunta (`confiança` baixa na linha).
- A normalização é a peça que decide tudo, então ela é **versionada e especificada** — `norm/v1`
  abaixo. Cada regra é uma promessa de que duas linhas são a mesma obra; por isso a lista é
  curta e conservadora.

## 2. `norm/v1` — a identidade da obra

Função pura, sem rede e sem banco: recebe `artist`, `album`, `title` e `durationMs`, devolve a
chave e a duração em segundos. A chave é `sha1(norm(artist) ‖ 0x1f ‖ norm(album) ‖ 0x1f ‖
norm(title))`; a duração fica fora da chave e é usada no casamento.

Regras aplicadas aos três campos:

1. Unicode NFD, remover marcas combinantes (acentos), caixa baixa.
2. Colapsar espaços e aparar as pontas; trocar `\t`, `\n` e `\r` por espaço.
3. Remover número de faixa inicial (`01 `, `1. `, `01-`) do **título**.
4. Remover marcadores de disco (`cd1`, `cd 2`, `disc 1`, `disco 2`) do **álbum**.
5. Remover sufixos entre parênteses, colchetes ou após ` - ` de uma **lista fechada**:
   `remaster`, `remastered`, `remasterizado`, `deluxe`, `deluxe edition`, `bonus`,
   `bonus track`, `mono`, `stereo`, `explicit`, `clean`, `clean version`.
6. `feat.`, `ft.`, `featuring` e o convidado que vem depois saem do **título**; o convidado
   **não** entra no artista da chave.
7. Pontuação final (`.,;:!`) sai; apóstrofos e `&` **ficam** como estão.

O que **não** se remove, de propósito, porque muda a gravação:

`live`, `ao vivo`, `acústico`, `acoustic`, `instrumental`, `demo`, `remix`, `edit`,
`radio edit`, `extended`, `reprise`, `session`.

Duração: segundos cheios. Casamento exige `|Δ| ≤ 3 s` e, na falta de duração em um dos lados,
aceita-se o casamento **só** quando a obra tem uma única linha no dataset.

Mudou uma regra? A versão sobe para `norm/v2` e o arquivo traz a versão no cabeçalho; o
importador só aceita `norm/v1` e avisa nas outras (nunca mistura).

## 3. Formato do arquivo de análises

TSV, uma linha por **valor agregado**, precedido de um cabeçalho obrigatório:

```
# amplia analises norm/v1
# key	artist	album	title	dur_s	bpm	key_pc	key_major	confidence	measurements
6f1c…	 a-ha	analogue	celice	221	115	9	0	0.31	3
6f1c…	 a-ha	analogue	celice	221	112	9	0	0.22	1
```

- `key` — a chave de `norm/v1`, hexadecimal.
- `artist`, `album`, `title` — **como o contribuidor tem**, para leitura humana; a importação
  reconstrói a chave a partir deles e confere com a coluna `key` (divergência = linha ignorada).
- `dur_s` — segundos.
- `bpm`, `key_pc`, `key_major` (`0` menor, `1` maior), `confidence`, `measurements` — a medição
  e quantas vezes ela foi obtida com esse mesmo valor.
- Várias linhas por obra são esperadas e desejadas: é o consenso.

O que o arquivo **não** leva: caminho, tamanho de arquivo, mtime, data de medição, playcount,
rating, skip, apelido de usuário. Nada que descreva hábito.

## 4. Importação — as regras de confiança

1. **A medição local nunca é sobrescrita.** Se a faixa tem `analyzed = 1` no banco, a herança é
   descartada em silêncio.
2. **Sem medição local**, a linha herdada vira um *prior*: grava `bpm`, `key_pc`, `key_major`,
   `bpm_confidence × 0,7` e marca `analyzed = 2` (herdada, não medida aqui).
3. **Quando o arquivo é tocado**, a análise local mede e substitui o prior (`analyzed = 1`).
   A herança é ponto de partida, não resultado.
4. **Consenso**: entre as linhas da obra, vence a que tiver maior soma de `measurements`
   (empate: maior `confidence` média; novo empate: a de menor `bpm`).
5. **Sanidade**: linha com `bpm` fora de 20–400, `key_pc` fora de 0–11, `confidence` fora de
   0–1, `dur_s` fora de 1–3600 ou `measurements` < 1 é ignorada e contada no relatório final.
6. A importação inteira roda em **uma transação**, termina com `flush()` e mostra um resumo
   ("312 herdadas, 41 já medidas aqui, 3 linhas inválidas").

## 5. Exportação

- Escopo: **biblioteca inteira** ou **um artista** (o que o pedido original chamava de banda).
- Só exporta `analyzed = 1` — herança emprestada não se re-exporta, para o dataset não virar
  telefone sem fio.
- Nome sugerido: `amplia-analises-<AAAAMMDD>-<escopo>.tsv` (data no **nome do arquivo**, não
  na linha).

## 6. Perfis (F6)

Um perfil é o que o app já sabe representar: o `HumorPreset` — agitação, tom, estabilidade,
mistura e o léxico de gênero — mais um nome. JSON, um objeto:

```json
{
  "schema": "amplia-perfil/v1",
  "name": "metalhead de academia",
  "author": "cassiofiorin",
  "humor": { "agitation": 88, "tone": 10, "stability": 45 },
  "blend": 0.35,
  "genres": "metal, hardcore, industrial"
}
```

- Exportar: "Salvar como…" já cria o preset no banco; ganha um "Exportar perfil…".
- Importar: entra como preset salvo com o nome do autor ao lado ("metalhead de academia —
  cassiofiorin"), nunca como preset de fábrica.
- Escopo duro: **sem histórico**. Nada do que você pulou ou ouviu sai do banco para o perfil.

Ao lado do perfil (os "pesos"), existe o **resumo de gosto**: um retrato agregado do que a
biblioteca e o uso dizem, sem nada que identifique a pessoa nem as faixas. O formato está na
seção 11; decisão de canal em **D-171**.

## 7. O repositório

- **Repo irmão**, `amplia-dados`, não uma pasta dentro do `Amplia`: o código é GPL-3.0-or-later
  e os dados querem licença própria (CC0-1.0), e PR de dados não deve puxar o CI do app.
- Estrutura: `analises/<A-Z>/<artista-slug>.tsv` (um arquivo por artista evita PR conflitante),
  `perfis/<slug>.json` (os pesos), `gostos/<id>.tsv` (o resumo, seção 11), `index.json` gerado
  pela CI (id, `sha256`, tamanho e estatísticas de cada arquivo), `CONTRIBUTING.md` (como
  exportar e abrir PR) e `scripts/valida.py`.
- **O app lê o `index.json`**, não lista o repositório: uma consulta em vez de dezenas, e sem
  esbarrar no limite de 60 consultas/hora anônimas da API. Depois baixa só o arquivo escolhido,
  confere o `sha256` do índice e importa com as regras da seção 4.
- **Envio por PR, por enquanto (D-171):** o diálogo mostra o texto exato do arquivo, copia para
  a área de transferência e abre
  `https://github.com/cassiofiorin/amplia-dados/new/main/gostos?filename=<id>.tsv` — o usuário
  cola, abre o PR, a CI valida e o merge é manual. Dois cliques, sem conta nova, sem servidor.
- **Serviço de hospedagem, previsto para quando a base crescer:** Worker (plano gratuito) +
  R2/D1 recebendo `POST` do mesmo arquivo, com validação no próprio Worker e uma Action noturna
  exportando para o repositório — o dado continua público e PR-ável, mas o envio deixa de passar
  por PR. O app aponta para uma **URL de diretório configurável**, então trocar de backend não
  exige release. Gatilho para ligar o serviço: quando a revisão manual de PR virar gargalo (na
  prática, mais de um punhado de envios por semana) ou quando o compartilhamento em um clique
  for o que destrava a adesão.
- CI do repo: valida esquema, faixas de valor, chave recomputada, versão `norm/v1`, duplicata
  exata e — quando houver fingerprint na linha — gravação repetida.
- `README` do repo diz o que está sendo compartilhado e o que **não** está, com uma frase sobre
  fingerprint não ser áudio e não permitir reconstruir a música.

## 8. Perguntas ainda abertas

1. Importação **manual** (escolher arquivo) no v1, com download direto do repositório depois?
   A manual combina com "nada de rede obrigatória" e é o que valida o formato.
2. ~~Nome do repositório~~: **`amplia-dados`** (decidido em 13/12).
3. O perfil vai **antes** ou **depois** das análises? (A ordem atual do roadmap diz depois: as
   análises são o alicerce, o perfil é o empréstimo de gosto.)

## 9. Segurança da importação

O arquivo é **dado de fora**, e o app trata assim: tudo que entra é texto, tudo que sai do
parser é número limitado, e nada do que está no arquivo vira caminho, comando ou SQL.

O que o arquivo **não** pode fazer, por construção:

- **Executar código** — não há script, plugin nem formato executável; o parser é uma função
  pura sobre linhas TSV, e a única coisa que ele produz é uma `ShareRow` com strings e números.
- **Escrever fora do banco** — o `path` da faixa local vem do banco, nunca do arquivo; o
  arquivo não tem coluna de caminho e nada do que ele diz é usado para abrir arquivo.
- **Injetar SQL** — todas as escritas usam `sqlite3_prepare_v2` com valores vinculados
  (`bindText`/`bind_double`); nenhum campo do arquivo é concatenado em SQL.
- **Apagar ou reescrever dados** — o `UPDATE` da herança toca só `bpm`, `key_pc`, `key_major`,
  `bpm_confidence`, `analysis_source` e `analyzed`, sempre na linha casada por chave e
  duração, e nunca numa faixa com `analyzed = 1`.
- **Estourar a memória sem aviso** — tamanho (32 MiB), número de linhas (2 milhões), obras
  (200 mil) e conteúdo binário (NUL) são recusados antes do parse. O teto de obras é o que
  importa: cada obra vira uma linha na pré-visualização e uma decisão em memória; sem ele, um
  arquivo hostil dentro do teto de bytes gastaria centenas de MB antes de o usuário ver algo.
- **Tirar o app do ar por número malformado** — `from_chars` recusa NaN e infinito; faixas de
  bpm, tom, duração e confiança são conferidas; linha fora da faixa é contada e ignorada.

O risco que **não** se resolve no parser é o de **envenenamento de dados**: um arquivo pode
declarar BPM e tom errados para obras reais, e isso desvia a Rádio local e as listas de humor
até a faixa ser tocada aqui. Mitigação em vigor: **pré-visualização** antes de gravar, com o
destino de cada obra e o total que seria herdado. Ainda planejado: um registro da importação (o
que entrou, de qual arquivo) para desfazer em bloco.
A chave reconstruída confere que a linha fala da obra que diz falar; não confere que o valor é
verdadeiro — isso só a audição local confere.

Detalhe de privacidade, não de segurança: o arquivo **exportado** leva artista, álbum, título e
duração. É a identidade da obra, e é justamente o que permite casar na outra biblioteca.

### 9.1. Depois da importação: o dado ganha a tela

A pergunta seguinte é o que acontece quando uma tag — importada ou lida de um arquivo de áudio
— chega à interface. A resposta curta: **nada é executado**, e o que pode acontecer é a
interface *desenhar* o que foi escrito.

- **Nenhum caminho de execução.** O app não chama shell com dado de tag: as duas chamadas a
  `QProcess` usam o próprio binário (`exec "…"` com caminho fixo, para reiniciar). O `openUrl`
  só abre arquivo local escolhido pelo usuário.
- **SQL sempre vinculado.** Toda consulta que toca texto de tag usa `sqlite3_prepare_v2` com
  `bindText`; nenhum valor vira parte do SQL. Teste do parser usa artista
  `x'; DROP TABLE tracks;--` e o banco fica inteiro.
- **URL sempre com `QUrlQuery`.** Scrobble e MusicBrainz passam os campos por `QUrlQuery`, que
  codifica espaço, `&` e `=`: não dá para injetar parâmetro na consulta.
- **Nada de tag vira caminho.** Não há renomear por tag na interface; o `path` das operações
  vem do banco, e o diário do autotag grava em diretório fixo de cache.
- **HTML em `QLabel`/`QMessageBox`** é o ponto que restava: por padrão o Qt interpreta texto que
  *parece* marcação. Não há script nem rede nesse caminho (`javascript` não roda, `http` não é
  buscado), mas `file:` pode ser lido para desenhar uma imagem local, e marcação pode quebrar o
  layout. Onde texto de fora entra em rótulo — caminho no Alt+3, nome do disco no autotag,
  mensagens com nomes de arquivo — o formato passou a ser **`Qt::PlainText`**; a tabela da
  pré-visualização e as listas do Qt já desenham texto puro.
- **Log não é tela.** `qInfo` com tag pode forjar linha de log (quebra de linha no texto); isso
  suja diagnóstico, não executa nada. Se virar problema, o log passa a escapar controle.

## 10. Desfazer uma importação

Cada importação grava um **recibo**: o nome do arquivo, a data, quantas obras herdou e, para cada
faixa tocada, o estado que ela tinha antes. O desfazer está em **Opções ▸ Desfazer importação de
análises…** e age só sobre a importação mais recente.

A regra é a mesma da importação, invertida: **a medição feita aqui manda**. O desfazer devolve a
faixa ao estado anterior apenas se ela ainda estiver como a herança a deixou (`analyzed = 2`,
`analysis_source = 'shared'` e o mesmo BPM). Se a faixa foi medida depois — pelo tocador, pela
avaliação rápida ou por outra importação — ela é **preservada** e o relatório conta quantas
ficaram. Desfazer não desfaz trabalho local.

O recibo é apagado depois de usado: o botão não promete duas vezes a mesma volta, e o banco não
cresce com histórico de importações que ninguém vai desfazer.

## 11. `gosto/v1` — o resumo de gosto

O resumo é o que o app já sabe agregar, sem nada que identifique a pessoa nem a faixa. Uma
linha por medida, com contagem — o mesmo espírito do `norm/v1`, em TSV:

```tsv
# amplia gosto/v1
# id 9f2c1a7b4e6d0c83	mes 2026-12	app 1.4.0
genero	rock	18
genero	pop	12
genero	eletronico	7
bpm_faixa	90-99	11
bpm_faixa	120-129	22
tom	E maior	9
tom	G menor	6
pulo	<10%	1
horas	50-99	1
```

**O que nunca entra:** caminho, nome de artista, título, álbum, data de audição, IP, nome de
máquina, `id` de biblioteca. **Como anonimizar de verdade:** o `id` é **aleatório** (16 hex),
gerado no momento do envio, não derivado de nada do sistema; o mês é o único dado temporal; as
categorias são grosseiras de propósito (faixas de BPM de 10, taxa de pulo em quatro degraus,
horas em cinco degraus). Sobreposições únicas continuam possíveis — por isso o diálogo avisa que
o arquivo é **público e permanente** e mostra o texto completo antes de qualquer envio.

**Consentimento:** nada sai da máquina sem o clique explícito; o padrão é não compartilhar. Para
retirar, existe o caminho inverso: um PR removendo o arquivo (o histórico do git mantém o
registro do que foi enviado — o aviso diz isso com todas as letras).

**O que o app faz com isso:** comparar o resumo local com os disponíveis (proximidade de gênero,
faixa de BPM, taxa de pulo) e sugerir humores que combinam — sugestão, nunca aplicação
automática. O resumo é entrada de recomendação; os **pesos** (`perfis/`) continuam sendo o que
alguém instala de fato.

**Validação no CI:** esquema e chaves conhecidas, faixas de valor, contagens monotonamente
plausíveis (soma de gênero > 0), tamanho máximo de 8 KB, nenhuma URL ou caminho no corpo,
`sha256` recalculado no `index.json` e duplicata exata recusada.
