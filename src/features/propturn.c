/* propturn.c (included by props.c): how a placed object is turned and tilted. Tested by tests/unit/test_propturn.c */
/* Cosine and sine of an angle in degrees with nothing but + and *: those of the C library are Windows' own, and two PCs can have different last digits (another version, another processor). A hair of difference in where an object
 * stands, and the match ends when somebody touches it ("Recovering game state") */
static void turn_of(float deg, float *c, float *s) {
    double d = deg, q = d / 90;
    long long n = (long long)(q < 0 ? q - 0.5 : q + 0.5);
    double a = (d - (double)n * 90) * 0.017453292519943295, b = a * a;
    double si = a * (1 - b / 6 * (1 - b / 20 * (1 - b / 42 * (1 - b / 72 * (1 - b / 110 * (1 - b / 156))))));
    double co = 1 - b / 2 * (1 - b / 12 * (1 - b / 30 * (1 - b / 56 * (1 - b / 90 * (1 - b / 132)))));
    int k = (int)(n & 3);
    *c = (float)(k == 0 ? co : k == 1 ? -si : k == 2 ? -co : si);
    *s = (float)(k == 0 ? si : k == 1 ? co : k == 2 ? -si : -co);
}
/* how it stands, rows: its right, its front, its up. Heading 0 = +y, clockwise, like player_info; then pitch round its own right side (its front goes up), then roll round its own front (it leans to its right) */
static void turn_rows(float heading, float pitch, float roll, float *r) {
    float c, s, cp, sp, cr, sr;
    turn_of(heading, &c, &s); turn_of(pitch, &cp, &sp); turn_of(roll, &cr, &sr);
    const float right[3] = { c, -s, 0 }, front[3] = { s * cp, c * cp, sp }, up[3] = { -s * sp, -c * sp, cp };
    for (int k = 0; k < 3; k++) { r[k] = right[k] * cr - up[k] * sr; r[3 + k] = front[k]; r[6 + k] = up[k] * cr + right[k] * sr; }
}
/* the box (min, max, its own axes) around a box that is turned like that */
static void turn_box(float heading, float pitch, float roll, const float *in, float *out) {
    float r[9], o[6];
    turn_rows(heading, pitch, roll, r);
    for (int k = 0; k < 3; k++) {
        float mid = 0, half = 0;
        for (int i = 0; i < 3; i++) { mid += (in[i] + in[i + 3]) * 0.5f * r[i * 3 + k]; half += (in[i + 3] - in[i]) * 0.5f * fabsf(r[i * 3 + k]); }
        o[k] = mid - half; o[k + 3] = mid + half;
    }
    memcpy(out, o, sizeof(o));
}
/* the same as a quaternion x y z w (the physics' rotation) */
static void turn_quat(float heading, float pitch, float roll, float *q) {
    float c, s, cp, sp, cr, sr;
    turn_of(heading * 0.5f, &c, &s); turn_of(pitch * 0.5f, &cp, &sp); turn_of(roll * 0.5f, &cr, &sr);
    const float h[4] = { c * sp, -s * sp, -s * cp, c * cp };      /* heading and pitch together; then the roll */
    q[0] = h[0] * cr - h[2] * sr; q[1] = h[1] * cr + h[3] * sr; q[2] = h[2] * cr + h[0] * sr; q[3] = h[3] * cr - h[1] * sr;
}
