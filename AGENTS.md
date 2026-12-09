# AGENTS.md — CreatorCanvas

Instruções prácticas para agentes de código e colaboradores neste repositório.

## Antes de tocar no código
- Lê [README.md](README.md), [CONTRIBUTING.md](CONTRIBUTING.md), [DOCUMENTATION.md](DOCUMENTATION.md) e [SECURITY.md](SECURITY.md).
- Não destruas trabalho não commitado: este worktree pode ter alterações locais pendentes; preserva-as e trabalha por cima.
- Não cries binários/artefactos na raiz; `build/` está ignorado e os AppImage/DEB na raiz não são versionados.

## Build e testes (Linux)
```bash
cmake --preset linux-debug
cmake --build --preset linux-debug --parallel 4
ctest --test-dir build/linux-debug --output-on-failure
```
Para o worktree já configurado em `build/`:
```bash
cmake --build build --parallel 4
ctest --test-dir build --output-on-failure
```

## Verificações rápidas úteis
```bash
python3 scripts/check_locales.py                 # JSON válido, paridade de chaves com en, cobertura do .qrc
QT_QPA_PLATFORM=offscreen ./build/bin/CreatorCanvas --smoke-test
QT_QPA_PLATFORM=offscreen ./build/bin/CreatorCanvas --render-benchmark
QT_QPA_PLATFORM=offscreen ./build/bin/CreatorCanvas --ui-snapshot /tmp/shots
git diff --check
```

## Regras de qualidade
- C++20, Qt 6, CMake ≥ 3.24; não introduzas dependências novas sem explicar porquê.
- Toda string de utilizador passa por `I18nService::t(...)` e entra nos três catálogos (`en`, `pt-BR`, `sv`); corre `scripts/check_locales.py`.
- Novas ações devem ser registadas em `ActionManager` (`add("id", action)`) para ficarem pesquisáveis na command palette e configuráveis no editor de atalhos; `test_shortcuts` falha se houver atalhos duplicados.
- Mudanças de UI/layout devem considerar os snapshots (`--ui-snapshot`) e os breakpoints de [src/ui/designtokens.h](src/ui/designtokens.h).
- Export/batch: usa `ExportCoordinator` / `BatchCoordinator`; não voltes a duplicar regras de sufixo/sanitização no `MainWindow`.
- Segurança: ficheiros `.creatorcanvas`/imagens são input não fiável; mantém os limites de zip-bomb, path traversal, SHA-256 e o cap de 256 MP.
- Não abras issue pública para vulnerabilidades; usa GitHub Security Advisories (ver [SECURITY.md](SECURITY.md)).

## Convenções de commit/PR
- Conventional Commits (`feat:`, `fix:`, `docs:`, `test:`, `refactor:`) ou marcador de milestone (`M<n>: ...`).
- PR deve incluir testes/adicionados ou atualizados e, quando relevante, `ctest`, `--smoke-test`, `check_locales.py` e snapshots.
- Windows/NSIS: o teste de uninstall silencioso é bloqueante na release; valida no runner Windows antes de publicar.

## Limites conhecidos
- `src/ui/mainwindow.cpp` continua grande; corta-o incrementalmente com testes, não num rewrite em bloco.
- GPU/viewport acelerado ainda não existe; o renderer é software com caches.
- macOS não é alvo de distribuição suportado ainda.
