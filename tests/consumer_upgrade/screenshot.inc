aurora::Status status = window.saveScreenshot("shot.png", 1.5f);
if (!status) {
    std::fprintf(stderr, "screenshot failed: %s\n", status.error().toString().c_str());
    return 1;
}
