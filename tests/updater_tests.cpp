#include "updater.hpp"

#include <stdexcept>

static void require(bool condition) {
    if (!condition) throw std::runtime_error("version comparison test failed");
}

int main() {
    require(isNewerVersion("v0.3.2", "0.3.1"));
    require(isNewerVersion("0.4.0", "0.3.99"));
    require(isNewerVersion("1.0", "0.99.99"));
    require(!isNewerVersion("0.3.1", "v0.3.1"));
    require(!isNewerVersion("0.3", "0.3.0"));
    require(!isNewerVersion("latest", "0.3.1"));
    require(!isNewerVersion("0.4.0-rc1", "0.3.1"));
}
