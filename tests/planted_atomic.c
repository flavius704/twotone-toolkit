/* Not part of the library. Atomics leave no trace in the object file, so this
 * proves that the check finds them in the source. */
void tti_planted(int *a);

void tti_planted(int *a)
{
    __atomic_store_n(a, 1, __ATOMIC_SEQ_CST);
}
