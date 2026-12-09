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
    return 0;
}
