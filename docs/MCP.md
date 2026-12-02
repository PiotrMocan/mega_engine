# MCP control plane

## Проверка сохранённого уровня без запуска движка

Сервер работает с каталогом проектов в режиме чтения. Для подключения MCP-клиента
укажите команду `python` и аргументы `-B C:/GDF/mega_engine/scripts/scene_spatial_mcp.py --projects-root C:/GDF/projects`.
Достаточно обычного Windows Python 3.10+. Сервер читает с диска выбранную сцену и меши при каждом запросе.

| Инструмент | Что возвращает |
| --- | --- |
| `level.nodes` | Поиск по имени, UUID и пути ассета, страницы по 64 узла, ссылки на подуровни. |
| `level.bounds` | Габариты LOD0 в мировых координатах с учётом родительских трансформаций, число треугольников и объявленный коллайдер. |
| `level.contacts` | Сначала проверяет габариты двух моделей, затем контакты их треугольников. Указывает материалы и различает копланарное перекрытие площади и касание кромок в одной плоскости. При достижении лимита выдаёт `complete: false`. |
| `level.support` | Замеряет зазор под предметом по сетке 3×3. Дополнительно проверяет крайние точки фактического основания, чтобы отличить нависающий край столешницы от ножек или цоколя. |

Например, для `level.support` можно передать:

```json
{"project":"below_waterline","node":"Камбузный стол","supports":["deck2","deck1"],"tolerance_m":0.05}
```

По умолчанию открывается `startup_scene`. Поле `scene` позволяет выбрать другой файл или подуровень относительно `assets`. Используйте UUID при совпадении имён.
Инструменты измеряют авторскую геометрию LOD0 в сохранённой позе. Анимация, движения игровых скриптов, упрощение физических коллайдеров и альфа-маски в эту модель не входят.
Проверка контактов ищет общую поверхность или линию пересечения треугольников. Целиком вложенные замкнутые тела могут иметь пустой список таких контактов.
Для мебели на отдельных ножках проверяйте координаты лучей: сетка может пропустить узкую опору.

## Несколько агентов в одном редакторе (Windows)

1. Откройте игру в редакторе. В **Window → Participants** нажмите **Share this editor**.
   Панель показывает PID, имена подключённых агентов и занятые объекты. **Take over**
   освобождает область для человека. **Stop sharing** отключает все сессии.
   Эквивалент при запуске — `vulkan_editor.exe --project <папка игры> --agent-host`.
2. В MCP-клиенте каждого участника задайте команду `python` (Windows Python 3.10+)
   и аргументы `-B C:/GDF/mega_engine/scripts/editor_agents_mcp.py --name Lighting`.
   Каждому участнику нужно своё имя. Если редакторов несколько, добавьте
   `--editor-pid 12345` с PID из панели. Подключение локальное, в пределах учётной записи Windows.
3. Вызовите `agent.nodes`, выберите UUID и вызовите `agent.claim`. Для работы
   с потомками укажите `subtree: true`. После получения права перечитайте нужные
   объекты. Передайте выданный `ticket` и массив `operations` в `agent.commit`.
   Один успешный пакет создаёт одну запись в истории редактора и выдаёт новый
   билет. После ошибки пакет не применяется. Потеряв ответ, проверьте сцену и
   журнал перед повторной попыткой. Для освобождения используйте `agent.release`.
   Изменения видны сразу; каноническую сцену сохраняет пользователь через **Ctrl+S**.

```json
{
  "ticket": "<билет из agent.claim>",
  "operations": [
    {"op": "update", "uuid": "<UUID лампы>", "intensity_candela": 120, "range": 8},
    {"op": "update", "uuid": "<UUID другой лампы в этой ветке>", "translation": [0, 3, 2]}
  ]
}
```

В пустой сцене или для новой независимой части уровня вызовите `agent.create_branch`
с именем и новым UUID. Редактор создаст корневую папку и сразу выдаст билет на её ветку.

Доступны переименование, видимость, локальный transform, интенсивность и дальность
точечных источников и прожекторов. В зарезервированной ветке можно создавать
`folder`, `cube`, `point_light`, `spot_light`, переносить и удалять потомков.
Для создания передайте новый UUID, `name`, `parent` и `kind`. Корень резервации
остаётся на месте. Проверка учитывает текущие значения, компоненты и структуру
зарезервированной области. `agent.undo` отменяет последнюю собственную транзакцию
при сохранении билета и отсутствии последующих правок документа.

`agent.status` возвращает участников, области и события. Для следующего
чтения передайте полученный `cursor` как `after`. Если `history_gap` равен
`true`, обновите состояние через `agent.nodes`. Любой запрос продлевает срок
сессии (по умолчанию 90 секунд). После обрыва право освобождается по истечении
срока, для восстановления используйте `agent.reconnect`. На один редактор
доступны 8 участников, по одной резервации до 256 узлов, до 64 операций
в пакете и журнал последних 128 событий.

Для игрового теста подключите ещё один адаптер с отдельным именем и флагом
`--playtest`. Он экспортирует текущую сцену, копирует игровые ассеты и модуль
в приватный проект в `%TEMP%` и предоставляет обычные **runtime MCP**-инструменты
отдельной игры. Окно игры работает на отдельном рабочем столе Windows, звук
отключён. Закройте игру через `engine.quit` или закройте stdin адаптера для
уборки временного проекта. Проверка Windows из корня движка:

```powershell
python -B tests/editor_agents_smoke.py build/windows-release/bin/vulkan_editor.exe
```

## Vegetation Studio authoring profile

`vulkan_vegetation_studio.exe --mcp-stdio` exposes a dedicated standalone MCP server (`2025-11-25` over stdio) for procedural vegetation authoring, optimization profiling, and project publishing without altering `vulkan_editor`'s scene control plane. It redirects internal `std::cout` logs to `stderr`, provides 17 tools (`veg.list_presets`, `veg.get_state`, `veg.apply_preset`, `veg.set_recipe`, `veg.randomize_seed`, `veg.paint_foliage`, `veg.undo_paint`, `veg.redo_paint`, `veg.clear_paint`, `veg.set_arena`, `veg.set_camera`, `veg.export_to_project`, `veg.open_from_project`, `veg.list_project_vegetation`, `render.get_metrics`, `capture.screenshot`, `engine.quit`), and can be verified end-to-end with `scripts\vegetation_studio_mcp_smoke.ps1` (see `docs/VEGETATION_STUDIO.md`).

## Editor authoring profile

`vulkan_editor` использует тот же bounded stdio transport, но публикует отдельный
набор authoring tools:

```bat
build\windows-debug\bin\vulkan_editor.exe --mcp-stdio --no-validation
```

| Toolset | Инструменты |
| --- | --- |
| `editor` | `get_state` |
| `editor.selection` | `set` |
| `editor.scene` | `list_nodes`, `get_node`, `find_by_uuid`, `create_node`, `update_node`, `delete_node`, `reparent_node`, `duplicate_node`, `set_collider`, `remove_collider`, `set_rigid_body`, `remove_rigid_body`, `set_audio_source`, `remove_audio_source`, `set_audio_listener`, `remove_audio_listener`, `set_reverb_zone`, `remove_reverb_zone`, `set_animator`, `remove_animator`, `set_gameplay`, `remove_gameplay`, `save` |
| `editor.audio` | `set_bus`, `preview` |
| `editor.animation` | `preview` |
| `editor.gameplay` | `save_or_load` |
| `editor.prefab` | `save`, `instantiate`, `unpack` |
| `editor.camera` | `focus_selection` |
| `editor.history` | `undo`, `redo` |
| `editor.assets` | `list`, `import` |
| `editor.landscape` | `create_flat_ground`, `scatter_model` |
| `render` | `set_exposure`, `set_color_grading`, `set_subsurface`, `set_motion_blur`, `set_anti_aliasing` |
| `capture` | `screenshot` |
| `engine` | `quit` |

Hierarchy и asset listing пагинируются (`offset`, `limit`, максимум 1000).
Node handles содержат `index` и `generation`; после delete/undo/redo старый
handle нужно считать недействительным и снова получить через list/get. Import
ставится в background queue, а его состояние возвращает `editor.get_state`.
`create_node`/`update_node` принимают transform и visibility; для cube/ground
также доступны `base_color`, `metallic`, `roughness` и `ambient_occlusion`.
`scatter_model` принимает cooked `*.vcrasset.json`, count до 10 000, seed,
центр/размер XZ-области и scale range. Повторный вызов с теми же параметрами
создаёт те же transforms, но новые nodes. С параметром `"procedural": true`
команда возвращает один узел `vegetation_layer`. В этом режиме `count`
задаёт до 100 000 кандидатов, а необязательный `mask_path` указывает на PNG
относительно каталога assets проекта. Маска встраивается в сцену. При
отсутствии PNG используется полная плотность.
`selection.set` принимает generational handle либо `null`, раскрывает родителей
выбранного node в UI и отражается в `editor.get_state`. `duplicate_node`
копирует весь subtree одной Undo-транзакцией и выбирает новую root-копию;
`camera.focus_selection` кадрирует текущий выбор без изменения scene document.
Точный эквивалент ручного gizmo для AI — `editor.scene.update_node` с
`translation`, `rotation_degrees` и/или `scale`.
Звуковые компоненты управляются через `editor.scene.set_audio_source` /
`remove_audio_source`, `set_audio_listener` / `remove_audio_listener` и
`set_reverb_zone` / `remove_reverb_zone`, а живой микшер и предпрослушивание —
через `editor.audio.set_bus` и `editor.audio.preview`; их счётчики и телеметрия
5 шин (`master`, `music`, `sfx`, `voice`, `ui`) публикуются в `editor.get_state`.
Скелетная анимация и геймплей управляются через `editor.scene.set_animator` /
`remove_animator`, `editor.animation.preview` (play/pause/scrub/stop в Edit mode),
`editor.scene.set_gameplay` / `remove_gameplay` и `editor.gameplay.save_or_load`
(`start_play`, `stop_play`, `save` / `load` sandboxed `*.vcrsave.json`); ответы
`get_node`/`list_nodes` содержат `animator`, `gameplay` и метаданные `skeleton`
(кости/клипы/ skinned флаг), а `editor.get_state` публикует `animator_count`,
`gameplay_count`, `skinned_active_nodes` и блок `animation_gameplay`.

Нативный smoke editor-profile:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File `
  scripts\editor_mcp_smoke.ps1 `
  -ExePath build\windows-debug\bin\vulkan_editor.exe
```

Editor MCP изменяет только текущий authoring document. Запись canonical JSON
происходит исключительно через явный `editor.scene.save`.

## Runtime profile

`vulkan_cube` может работать как локальный MCP stdio server. Режим запускается
явно, поэтому обычный renderer и benchmark не получают фонового потока, JSON
parser, queue polling или screenshot usage flag:

```bat
build\windows-release\bin\vulkan_cube.exe --mcp-stdio --no-validation
```

MCP-клиент должен запускать этот процесс как stdio child process. В
`--mcp-stdio` stdout зарезервирован только для newline-delimited JSON-RPC,
диагностика движка перенаправляется в stderr.

Пример общей конфигурации клиента (точное имя корневого поля зависит от
конкретного MCP host):

```json
{
  "mcpServers": {
    "vulkan_cube": {
      "command": "C:\\GDF\\vk_test\\build\\windows-release\\bin\\vulkan_cube.exe",
      "args": ["--mcp-stdio", "--no-validation"]
    }
  }
}
```

## Toolsets

Имена инструментов сгруппированы стабильными тематическими префиксами:

| Toolset | Инструменты |
| --- | --- |
| `debug` | `get_capabilities`, `get_state`, `get_metrics`, `reset_metrics` |
| `test` | `run_self_check`, `set_roof` (только `--lighting-room`) |
| `lighting` | `set` (hour, cycle, gi) |
| `capture` | `screenshot` |
| `render` | `set_mode`, `set_instances`, `set_gpu_workload`, `set_present_mode`, `set_shadow_resolution`, `set_shadow_cache`, `set_tone_mapper`, `set_exposure`, `set_color_grading`, `set_subsurface`, `set_motion_blur`, `set_anti_aliasing`, `set_depth_prepass`, `set_lod_fade` |
| `window` | `set_fullscreen`, `set_size`, `set_mouse_capture` |
| `input` | `key`, `mouse_move`, `mouse_button`, `release_all` |
| `engine` | `quit` |

Динамические сутки, GI, счётчики и проверочная комната описаны в [DYNAMIC_LIGHTING.md](DYNAMIC_LIGHTING.md).

`tools/list` возвращает JSON Schema и risk annotations для каждого инструмента.
Результаты содержат одновременно текстовый JSON и `structuredContent`.
`capture.screenshot` дополнительно возвращает MCP `ImageContent` с PNG.

### Ввод

MCP input является детерминированным engine-local вводом. Он проходит через тот
же action path, что SDL keyboard/mouse events, но не посылает глобальные события
в Windows/Linux и не может управлять другими приложениями.

Для движения удобно использовать пары вызовов:

```text
input.key {"key":"w","action":"down"}
input.mouse_move {"delta_x":120,"delta_y":-25}
input.key {"key":"w","action":"up"}
```

`press` создаёт однокадровый импульс для movement keys и одно срабатывание для
action keys. MCP-вызов `escape` безопасно отпускает mouse capture; завершение
процесса выполняется явно через `engine.quit`, чтобы JSON-RPC ответ гарантированно
успел уйти клиенту.

Для сглаживания доступны те же engine-local клавиши, что и в окне: `f6`
переключает `off`/SMAA/MSAA2/MSAA4/FSR 3, `f7` понижает, а `f8` повышает
качество SMAA/FSR. Typed `render.set_anti_aliasing` принимает `off`, `smaa`,
`fsr3`, `msaa2x` или `msaa4x`. Для `method: "smaa"` optional поле
`smaa_mode` принимает `"1x"` или `"t2x"`; с другим методом это поле считается
ошибкой. Одинаковая typed schema действует в runtime и editor profiles:

```text
render.set_anti_aliasing {"method":"smaa","smaa_mode":"t2x"}
render.set_anti_aliasing {"method":"smaa","smaa_mode":"1x"}
```

`debug.get_capabilities` публикует `anti_aliasing.smaa_modes`, support FSR/MSAA,
formats и resolve policy. Runtime `debug.get_state` и editor `editor.get_state`
возвращают `smaa_mode`, `smaa_temporal`, `smaa_history_valid`,
`smaa_temporal_phase`, `smaa_history_resident_bytes`, history width/height,
`smaa_history_incremental_bytes` и `smaa_history_reuses_fsr_output`. При 1080p
T2x сообщает 31.64 MiB общей resident history capacity и 0 incremental bytes,
поскольку использует два per-frame `RGBA16F` FSR outputs. Benchmark JSON также
содержит `smaa_mode`, `smaa_temporal_samples`, `smaa_history_resident_bytes`,
`smaa_history_incremental_bytes` и `smaa_history_reuses_fsr_output`.
Full SSS и MSAA взаимоисключающие.

Typed `render.set_motion_blur` атомарно принимает все семь полей:

```text
render.set_motion_blur {"mode":"all","quality":"high","shutter":"centered","angle_degrees":180,"maximum_radius_pixels":32,"camera_fade_start":0,"camera_fade_end":0}
```

`mode` — `off|camera|objects|all`, `quality` — `low|high` (8/16 taps),
`shutter` — `centered|trailing`; angle ограничен 0–360°, radius 1–64 px.
Camera fade выключается двумя нулями либо требует `start < end` в диапазоне
0–10000. Runtime `debug.get_state` и editor `editor.get_state` возвращают
`motion_blur.mode_requested`, `mode_actual`, quality, shutter, angle, radius и
fade. Benchmark JSON дублирует requested/actual settings и публикует отдельный
`average_gpu_motion_blur_ms`.

Active blur поддерживает AA Off/SMAA1 и FSR Native. Для SMAA он выполняется до
edge detection, для FSR Native — после upscale. MSAA, SMAA T2x и scaled FSR
возвращают ошибку совместимости. HUD/editor компонуются после blur. Пауза больше
250 ms, camera cut или смена настроек сбрасывают temporal state. Runtime/editor
smoke inventories содержат 31/49 tools.

### Screenshot

Захват выполняется без `vkDeviceWaitIdle()`:

1. capability surface/format проверяется до добавления
   `VK_IMAGE_USAGE_TRANSFER_SRC_BIT`;
2. следующий отрисованный swapchain image копируется в host-visible readback
   buffer;
3. CPU читает buffer только после fence соответствующего `FrameContext`;
4. BGRA при необходимости преобразуется в RGBA;
5. PNG и base64 кодируются в MCP I/O thread.

Одновременно разрешён один capture. Максимальный raw readback — 256 MiB.
Minimized/0×0 window и surface без transfer-source support возвращают tool
error, а не пытаются использовать неподдерживаемый Vulkan path.

Нативный Windows smoke проверяет handshake, discovery, runtime self-check,
реальный GPU capture, PNG и graceful shutdown:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\mcp_smoke.ps1 `
  -ExePath build\windows-debug\bin\vulkan_cube.exe -Validation
```

Параметр `-ScreenshotPath capture.png` опционально сохраняет полученный через
MCP PNG для визуальной проверки; такой локальный файл не коммитится.

## Архитектурные гарантии

- MCP выключен по умолчанию; swapchain transfer-source usage и MCP queue polling
  в обычный render path не добавляются.
- JSON parsing, schema generation, PNG и base64 не выполняются в render thread.
- Между I/O и main/render thread находятся bounded SPSC queues на 64 элемента.
- В main loop нет mutex, blocking wait или steady-state allocation от MCP.
- Все Vulkan/window mutations выполняются владельцем — main/render thread.
- Queue operations используют release/acquire ordering и single-writer
  ownership.
- Закрытие stdin штатно завершает engine; `engine.quit` сначала отправляет tool
  result и только затем останавливает main loop.
- Максимальный входящий JSON-RPC message ограничен 1 MiB.

## Совместимость

Сервер реализует стабильную ревизию MCP `2025-11-25`: `initialize`,
`notifications/initialized`, `ping`, `tools/list`, `tools/call` и stdio
transport. На 2026-07-26 ревизия `2026-07-28` остаётся release candidate/draft,
поэтому stateless `server/discover` пока намеренно не объявлен.

## Расширение

Новая операция добавляется как типизированная команда:

1. добавить `McpCommandType` и bounded payload в `mcp_control.hpp`;
2. объявить tool и JSON Schema в `mcp_server.cpp`;
3. валидировать JSON на I/O thread и преобразовать его в `McpCommand`;
4. выполнить команду в `Application::execute_mcp_command`;
5. вернуть typed/structured result и добавить regression test.

Нельзя передавать в render thread произвольный JSON, raw owning pointer или
callback с неочевидным lifetime. Долгие операции должны получить отдельный
bounded async job/task path, а не блокировать кадр.
