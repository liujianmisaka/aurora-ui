import aurora.core;

int main() {
    const aurora::Point point{1.0f, 2.0f};
    const aurora::Error error = aurora::Error::make(aurora::ErrorCode::InvalidArgument, "component consumer");
    if (point.x != 1.0f || point.y != 2.0f) {
        return 1;
    }
    if (error.code != aurora::ErrorCode::InvalidArgument) {
        return 2;
    }
    return 0;
}
