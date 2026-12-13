import std;
import aurora.network;

int main() {
    aurora::HttpResponse response;
    response.status_code = 200;
    if (!response.ok()) {
        return 1;
    }
    const aurora::HttpRequest request;
    if (request.url.empty() && !request.headers.empty()) {
        return 2;
    }
    // No Application or UI dispatcher. An empty URL fails without network I/O.
    auto handle = aurora::HttpClient::sendAsync(request);
    if (handle->wait() || !handle->isFinished()) return 3;
    const auto saved = handle->result();
    if (!saved || *saved) return 4;
    handle->cancel();
    const auto after = handle->result();
    return handle->isCancelled() && after && !*after ? 0 : 5;
}
