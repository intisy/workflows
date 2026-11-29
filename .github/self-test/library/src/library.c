#if defined(_WIN32)
#define SELF_TEST_LIBRARY_EXPORT __declspec(dllexport)
#else
#define SELF_TEST_LIBRARY_EXPORT __attribute__((visibility("default")))
#endif

unsigned int self_test_library_definition_size(void);

typedef struct self_test_library_definition {
    unsigned int size;
} self_test_library_definition;

static self_test_library_definition definition;

SELF_TEST_LIBRARY_EXPORT const void *self_test_library_definition_of(void) {
    definition.size = self_test_library_definition_size();
    return &definition;
}
