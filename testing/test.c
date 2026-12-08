#include <stdio.h>
#include <stdlib.h>
#include <dlfcn.h>

int main() {
  const char* error;

  void* handler = dlopen("/usr/lib/libm.so.6", RTLD_LAZY);
  if (!handler) {
    fprintf(stderr, "failed to load. %s \n", dlerror());
    exit(1);
  }

  typeof(double (double)) *cosine = dlsym(handler, "cos");
  error = dlerror();
  if (error != NULL) {
    fprintf(stderr, "failed to get. %s \n", dlerror());
    exit(1);
  }

  float cos_out = (*cosine)(0.6969);
  printf("cos(0.6969) = %f\n", cos_out);

  dlclose(handler);
}
