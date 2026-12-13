// Always create a new private directory. Never mutate the --form argument.
if (!std::filesystem::create_directory(fileExercise))
    return 61;
const auto scratch = fileExercise / "file.aurora.ui";
const auto other = fileExercise / "other.aurora.ui";
std::string source = "# keep unchanged\r\npanel name=root vendor=extra width=400 height=350\r\n";
std::ofstream(scratch, std::ios::binary) << source;
// Save All must not include an arbitrary input form.
files.tab().path.clear();
files.tab().disk.reset();
files.choose = [&](int) -> std::optional<File> { return fileExercise / "initial.aurora.ui"; };
if (!files.save(0))
    return 60;
openTab(scratch);
if (files.current != 1 || !files.save(1) || diskBytes(scratch) != source)
    return 62;
files.confirmOverwrite = [](const File&) { return false; };
files.choose = [](int) -> std::optional<File> { return {}; };
submit("title", "editor");
auto draft = current_text();
const std::string outside = "panel name=disk\n";
std::ofstream(scratch, std::ios::binary) << outside;
save.clicked.emit();
if (current_text() != draft || diskBytes(scratch) != outside || !files.anyDirty())
    return 63;
save_as.clicked.emit();
if (files.tab().path != scratch || !files.anyDirty())
    return 64;
new_document.clicked.emit();
submit("name", "newForm");
if (files.save(files.current) || !files.tab().path.empty())
    return 65;
switchTab(1);
if (current_text() != draft)
    return 66;
undo.clicked.emit();
if (files.tab().dirty(designer))
    return 67;
redo.clicked.emit();
if (current_text() != draft)
    return 68;
files.choose = [&](int) -> std::optional<File> { return other; };
save_as.clicked.emit();
if (diskBytes(scratch) != outside || diskBytes(other) != draft || files.tab().dirty(designer))
    return 69;
submit("title", "changedAgain");
const auto modified = current_text();
files.choose = [](int) -> std::optional<File> { return {}; };
if (files.saveAll() || diskBytes(other) != modified || !files.anyDirty() || files.tab().dirty(designer) ||
    !files.tabs[2].path.empty())
    return 70;
std::filesystem::remove(other);
submit("title", "keep");
if (files.save(1) || std::filesystem::exists(other) || !files.tab().dirty(designer))
    return 71;
files.confirmOverwrite = [](const File&) { return true; };
if (!files.save(1) || diskBytes(other) != current_text())
    return 72;
reload.clicked.emit();
if (files.tab().dirty(designer) || current_text() != *diskBytes(other))
    return 75;
switchTab(2);
if (designer.resource().root().attribute("name") != "newForm")
    return 73;
files.choose = [&](int) -> std::optional<File> { return fileExercise / "third.aurora.ui"; };
if (!files.saveAll() || files.anyDirty())
    return 74;
std::printf("Disk conflict, cancelled Save As, partial Save All, reload and history passed\n");
return 0;
