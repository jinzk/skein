#include "vm_host.h"

vm_host &ski_vm_host() {
    static vm_host host;
    return host;
}
