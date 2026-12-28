/* Not part of the library. tools/check-no-float.sh builds this file in to
 * prove that it would notice floating point. */
double tti_planted(double a, int b);

double tti_planted(double a, int b)
{
    return a * b;
}
