#ifndef MLKEM_TEST_H
#define MLKEM_TEST_H

#ifdef __cplusplus
extern "C" {
#endif

int mlkem_test_start(void);
int mlkem_randomized_keygen_test(void);
int mlkem_randomized_encapsulation_test(void);
int mlkem_randomized_kem_integration_test(void);
int mlkem_sca_measurement_start(void);

#ifdef __cplusplus
}
#endif

#endif
