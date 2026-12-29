#pragma once

#include <cstring>
#include <strings.h>

// Both values bind the server's durable-storage acknowledgement to this POST.
class Receipt {
public:
    Receipt(const char *id, const char *digest) : id_(id), digest_(digest) {}

    void header(const char *name, const char *value) {
        if (strcasecmp(name, "X-Stored-Photo-Id") == 0) {
            invalid_ |= sawId_ || strcmp(value, id_) != 0;
            sawId_ = true;
        } else if (strcasecmp(name, "X-Stored-SHA256") == 0) {
            invalid_ |= sawDigest_ || strcmp(value, digest_) != 0;
            sawDigest_ = true;
        }
    }

    bool confirmed(int status) const {
        return status == 204 && sawId_ && sawDigest_ && !invalid_;
    }

private:
    const char *id_;
    const char *digest_;
    bool sawId_ = false, sawDigest_ = false, invalid_ = false;
};
