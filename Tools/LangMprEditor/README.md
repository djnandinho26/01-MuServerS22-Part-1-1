# LangMprEditor — Editor, Extrator e Validador (`Lang.mpr` e Textos do Cliente S22)

Utilitário em **Python 3 puro** (sem dependências externas, GUI Tkinter + CLI completo) para abrir, buscar, editar, extrair, adicionar, deletar e reempacotar arquivos `.mpr` (`Lang.mpr` / `Muun.mpr`) e arquivos XML-XOR-32 (`CustomText.bmd`, `Lang.template`, etc.).

> [!IMPORTANT]
> A senha `LangMPRPassword` é lida automaticamente de `MuClient/Data/Local/ServerInfo.bmd` (nunca exibida no console). Toda gravação de `.mpr` cria backup `.bak`, usa **ZipCrypto + Deflate** e executa auto-verificação (`testzip()` + leitura byte a byte de todas as entradas) antes de substituir o arquivo.

---

## Como usar

### Interface Gráfica (GUI)
Execute `Abrir_LangMprEditor.bat` ou:
```powershell
python "Tools\LangMprEditor\lang_mpr_editor.py"
```
- **Aba 1 (`Arquivo .mpr`):** listar/filtrar entradas, busca global de texto, editar direto em memória, extrair 1 arquivo ou tudo, adicionar/substituir, deletar e salvar `.mpr` com backup `.bak`.
- **Aba 2 (`XML-XOR-32`):** decodificar, editar, validar placeholders `%d`/`%s` contra `Lang.template` e re-codificar `CustomText.bmd` (e demais XML-XOR-32 de `Data/Local/`).

### Linha de Comando (CLI)
```powershell
# Listar entradas internas
python "Tools\LangMprEditor\lang_mpr_editor.py" list "MuClient\Data\Lang.mpr"

# Buscar texto em todo o arquivo
python "Tools\LangMprEditor\lang_mpr_editor.py" search "MuClient\Data\Lang.mpr" "Lorencia"

# Extrair um arquivo ou tudo
python "Tools\LangMprEditor\lang_mpr_editor.py" extract "MuClient\Data\Lang.mpr" ".\out" --entry "/Text(kor).txt"
python "Tools\LangMprEditor\lang_mpr_editor.py" extract "MuClient\Data\Lang.mpr" ".\out"

# Adicionar ou substituir arquivo interno
python "Tools\LangMprEditor\lang_mpr_editor.py" put "MuClient\Data\Lang.mpr" "/Text(kor).txt" ".\out\Text(kor).txt"

# Deletar uma ou mais entradas
python "Tools\LangMprEditor\lang_mpr_editor.py" delete "MuClient\Data\Lang.mpr" "/ArquivoObsoleto.txt"

# Reempacotar pasta inteira em .mpr
python "Tools\LangMprEditor\lang_mpr_editor.py" repack ".\out" "Lang_novo.mpr"

# Decodificar / codificar / validar CustomText.bmd
python "Tools\LangMprEditor\lang_mpr_editor.py" bmd-decode "MuClient\Data\Local\CustomText.bmd" ".\CustomText.xml"
python "Tools\LangMprEditor\lang_mpr_editor.py" bmd-encode ".\CustomText.xml" "MuClient\Data\Local\CustomText.bmd"
python "Tools\LangMprEditor\lang_mpr_editor.py" bmd-validate "MuClient\Data\Local\CustomText.bmd" "MuClient\Data\Local\Lang.template"

# Comparar tabelas do Lang.mpr com MuServer/Data
python "Tools\LangMprEditor\lang_mpr_editor.py" diff-server "MuClient\Data\Lang.mpr" "MuServer\Data"
```

---

## Mapa Completo: Onde Editar Todos os Textos do Cliente e Servidor

| Camada | Local | Formato / Cifragem | O que contém | Ferramenta |
| :--- | :--- | :--- | :--- | :--- |
| **1. `Lang.mpr`** | `MuClient/Data/Lang.mpr` | XOR 3B (`20 13 77`) + ZIP ZipCrypto (`LangMPRPassword`) | **145 arquivos**, sendo **23 de texto**: `Text(kor).txt` (6.511 linhas de UI global), `Npcname(kor).txt`, `Dialog(Kor).txt`, `slide(kor).txt`, `MUQuestString(Kor).txt`, `GuideQuestString(Kor).txt`, `4ThTreeSkillTooltip.txt`, `ArcaBattleScript.txt`, `Credit.txt`, `EarringOptionText.txt`, `ErtelSetOptionText.txt`, `ParticleOptionText.txt`, `Guardiantooltip.txt`, `ItemLevelTooltip.txt`, `JewelOfHarmonyOptionName.txt`, `MixExpectedResultTooltip.txt`, `MUPassMissionText.txt`, `MUPassRewardText.txt`, `MBoxShop(kor).txt`, `movereq(kor).txt`, `JPmovereq.txt`, `Filter(kor).txt`, `FilterName(kor).txt` | `LangMprEditor` (este utilitário) |
| **2. Customizações `IGC.dll` (XML-XOR-32)** | `MuClient/Data/Local/CustomText.bmd` (+ `Lang.template`, `ServerListDisplay.bmd`, `CustomRank.bmd`, `DailyReward.bmd`, `ItemBank.bmd`, `ItemPriceSystem.bmd`, `SkinShop.bmd`, `ItemOptionSystem_Exc.bmd`, `ServerInfo.bmd`) | XML UTF-8 + XOR 32B (`g_btBMDKey`) | Janelas custom (`GameWindow`, `CommandWindow`, `AddStats`, `RankingPanel`, `AntiLag`, `Reconnect`, `Camera3D`, `ExpToolTip`, `BuffToolTip`, `ItemBank`, `DailyReward`, `OptionText`, `MapName`, `SkinShop`, `Emoji`, `UrlConfirm`) | `LangMprEditor` (aba XML-XOR-32) / `ServerInfoEditorCpp` |
| **3. `.bmd` binários Webzen** | `MuClient/Data/Local/*.bmd` | Binário fixo Webzen (XOR 3B `FC CF AB` em registros) | `item.bmd`, `itemtooltip.bmd`, `itemtooltiptext.bmd`, `itemsetoptiontext.bmd`, `itemleveltooltip.bmd`, `infotooltip.bmd`, `infotooltiptext.bmd`, `skill.bmd`, `skilltooltiptext.bmd`, `masterskilltooltip.bmd`, `muuntooltipinfo.bmd`, `npcdialogue.bmd`, `quest.bmd`, `questprogress.bmd`, `questwords.bmd`, `movereq.bmd`, `statoptiontext.bmd`, `helpdata.bmd`, `credit.bmd` | Ferramentas BMD Webzen externas |
| **4. Scripts Lua UI/Game** | `MuClient/Data/Custom/Scripts/UI/` (`.lua` → `.usc`) | LuaJIT / Lua 5.1 compilado/cifrado | Textos de janelas Lua (`SkinShop`, `Emoji`, `ConfirmUrl`, `Demo/*`) | Editar `.lua` e re-compilar para `.usc` (nunca distribuir `.lua` em produção) |
| **5. Textos do Servidor** | `MuServer/Data/Langs/English.xml` + `LangBase.xml` + `Strings.xml` + `ConsoleText.xml` | XML UTF-8 | Mensagens enviadas pelo `GameServer` (`%s`/`%d` devem manter contagem e ordem) | Editor de texto + `Tools\Sync-MuServer.ps1` |
| **6. Encoding / Fonte** | `MuClient/config.ini` (`[Language] Set = 7`, `[InstallFont]`) e `MuServer/Data/LangBase.xml` | INI / XML | Codepage (ex.: `7` = Western/CP1252 para PT-BR; `E` = UTF-8) | Bloco de notas (reiniciar cliente após alterar) |

> [!WARNING]
> **CRC AntiHack:** em `zSources/ClientDLL/AntiHack.cpp:106`, a DLL calcula `CEncDec::ComputeFileCRC("Data\\Lang.mpr")`. Se ativar checagem de CRC no servidor (`AntiHack.ini`), atualize o CRC após modificar `Lang.mpr`.
> **Placeholders:** em `CustomText.bmd` e `English.xml`, mantenha exatamente a mesma ordem e quantidade de `%d`, `%s`, etc. (o `IGC.dll` fecha o cliente se `CustomText.bmd` divergir de `Lang.template`).
