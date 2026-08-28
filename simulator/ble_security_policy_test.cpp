#include <cassert>

#include "BleSecurityPolicy.h"

namespace {

struct FakeSecurity {
  bool forceAuthentication = false;
  bool bonding = false;
  bool mitm = true;
  bool secureConnections = false;

  void setForceAuthentication(bool value) { forceAuthentication = value; }
  void setAuthenticationMode(bool bond, bool requireMitm, bool secure) {
    bonding = bond;
    mitm = requireMitm;
    secureConnections = secure;
  }
};

}  // namespace

int main() {
  FakeSecurity security;
  ble_security_policy::applyArduino3(security);

  assert(security.forceAuthentication);
  assert(security.bonding);
  assert(!security.mitm);
  assert(security.secureConnections);
}
