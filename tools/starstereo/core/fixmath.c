/*
 * FIXMATH.C -- integer arithmetic for STAR30 (see FIXMATH.H).
 *
 * CORDIC works in DEGREES: the table below is atan(2^-i) in degrees, so no
 * angle is ever converted to radians on the way in. The angle register runs in
 * Q9.22 (a Q16.16 table would carry up to eight LSBs of rounding through the
 * sixteen steps). Sixteen steps leave at most 0.0018 degrees, and one
 * first-order step on the residue (sin z = z this close to 0) takes cos and sin
 * to within 24 LSBs of Q2.30 (2e-8; each step's shift truncates) -- tested over
 * every angle, and far finer than the Q16.16 angle it was given. The axes
 * themselves are exact (cordic_rot): a horizontal line's sin 0 of -5 LSBs put
 * it above the horizon, and the lower hemisphere turned it round.
 */
#include <stdlib.h>
#include "fixmath.h"

#define CORDIC_N   16
static const s32 atan_deg[CORDIC_N] = {          /* atan(2^-i), degrees, Q9.22 */
    188743680L, 111421900L, 58872272L, 29884485L, 15000234L, 7507429L, 3754631L, 1877430L,
    938729L, 469366L, 234683L, 117342L, 58671L, 29335L, 14668L, 7334L
};
#define CORDIC_K   652032874L                    /* prod 1/sqrt(1+2^-2i), Q2.30 */
#define D2R_Q30    18740330L                     /* pi/180, Q2.30 */
#define R2D_Q22    240315917L                    /* 180/pi, Q9.22 */
#define DEG180     (180L << 16)
#define DEG90      (90L << 16)
#define DEG360     (360L << 16)

/* ---- the 64-bit operations: two instructions each on a 386 (an 8086 gets the compiler's 64-bit helpers) ---- */
#if defined(__WATCOMC__) && defined(__386__)
s32 mulsh_(s32 a, s32 b, int sh);
#pragma aux mulsh_ = \
    "imul edx"           \
    "shrd eax,edx,cl"    \
    __parm [__eax] [__edx] [__ecx] __value [__eax] __modify __exact [__eax __edx];

s32 divsh_(s32 a, s32 b, int sh);
#pragma aux divsh_ = \
    "cdq"                \
    "shld edx,eax,cl"    \
    "shl eax,cl"         \
    "idiv ebx"           \
    __parm [__eax] [__ebx] [__ecx] __value [__eax] __modify __exact [__eax __edx];

s32 accdiv_(u32 lo, s32 hi, s32 n);
#pragma aux accdiv_ = \
    "idiv ecx"           \
    __parm [__eax] [__edx] [__ecx] __value [__eax] __modify __exact [__eax __edx];

s32 mulsh(s32 a, s32 b, int sh) { return mulsh_(a, b, sh); }
static s32 divsh_raw(s32 a, s32 b, int sh) { return divsh_(a, b, sh); }
static s32 accdiv_raw(u32 lo, s32 hi, s32 n) { return accdiv_(lo, hi, n); }
#elif defined(__WATCOMC__)
/* 16-bit real mode (StarStereo 1.9): the product from four 16x16 MULs -- the compiler's general 64x64 helper is
   several times slower, and this is the counting's inner loop. Exactly (long long)a*b >> sh: the magnitude's 64-bit
   product, negated in two's complement when the signs differ, shifted arithmetically */
s32 mulsh(s32 a, s32 b, int sh)
{
    unsigned long ua = a < 0 ? 0UL - (unsigned long)a : (unsigned long)a, ub = b < 0 ? 0UL - (unsigned long)b : (unsigned long)b;
    unsigned long al = ua & 0xFFFFUL, ah = ua >> 16, bl = ub & 0xFFFFUL, bh = ub >> 16;
    unsigned long lo = al * bl, m1 = al * bh, m2 = ah * bl, hi = ah * bh, t;
    t = (lo >> 16) + (m1 & 0xFFFFUL) + (m2 & 0xFFFFUL);
    lo = (lo & 0xFFFFUL) | (t << 16);
    hi += (m1 >> 16) + (m2 >> 16) + (t >> 16);
    if ((a < 0) != (b < 0)) { lo = 0UL - lo; hi = ~hi + (lo == 0); }   /* -(hi:lo) */
    if (sh == 0) return (s32)lo;
    if (sh >= 32) return (s32)((long)hi >> (sh - 32));
    return (s32)((lo >> sh) | (hi << (32 - sh)));
}
static s32 divsh_raw(s32 a, s32 b, int sh) { return (s32)(((long long)a * ((long long)1 << sh)) / b); }
static s32 accdiv_raw(u32 lo, s32 hi, s32 n) { return (s32)((((long long)hi * 4294967296LL) + lo) / n); }
#else
/* the native test build: the same results, by the compiler's 64 bits -- and a tripwire. The 386's SHRD/SHLD take
   their count mod 32, so a shift of 32 or more is a different number in STAR30 and STAR93 than here (Lisle's
   intensity once shifted by 44: right natively, -2663 in Windows). The tests run this build; let them stop */
s32 mulsh(s32 a, s32 b, int sh) { if (sh < 0 || sh > 31) abort(); return (s32)(((long long)a * b) >> sh); }
static s32 divsh_raw(s32 a, s32 b, int sh) { if (sh < 0 || sh > 31) abort(); return (s32)(((long long)a * ((long long)1 << sh)) / b); }
static s32 accdiv_raw(u32 lo, s32 hi, s32 n) { return (s32)((((long long)hi * 4294967296LL) + lo) / n); }
#endif

static u32 uabs(s32 v) { return v < 0 ? (u32)0 - (u32)v : (u32)v; }

/* (a << sh) / b. A quotient that wouldn't fit is saturated: IDIV would
   otherwise raise a divide fault and end the program. */
s32 divsh(s32 a, s32 b, int sh)
{
    u32 ua = uabs(a), ub = uabs(b);
    int neg = (a < 0) != (b < 0);
    if (b == 0) return a == 0 ? 0 : (neg ? -0x7FFFFFFFL : 0x7FFFFFFFL);
    /* the quotient fits (|q| < 2^31) exactly when (|a| >> (31 - sh)) < |b| */
    if ((ua >> (31 - sh)) >= ub) return neg ? -0x7FFFFFFFL : 0x7FFFFFFFL;
    return divsh_raw(a, b, sh);
}

void acc_zero(acc64 *a) { a->lo = 0; a->hi = 0; }
void acc_add(acc64 *a, s32 v)
{
    u32 old = a->lo;
    a->lo += (u32)v;
    a->hi += (v < 0 ? -1 : 0) + (a->lo < old ? 1 : 0);
}
s32 acc_div(const acc64 *a, s32 n) { return n ? accdiv_raw(a->lo, a->hi, n) : 0; }

u32 isqrt32(u32 x)
{
    u32 r = 0, bit = 1UL << 30;
    while (bit > x) bit >>= 2;
    while (bit) {
        if (x >= r + bit) { x -= r + bit; r = (r >> 1) + bit; }
        else r >>= 1;
        bit >>= 2;
    }
    return r;
}

/* sqrt in Q2.30 by Newton's method from above: y <- (y + x/y) / 2 falls
   monotonically to floor(sqrt(x)); it stops when it stops falling. */
s32 frac_sqrt(s32 x)
{
    s32 y, z;
    if (x <= 0) return 0;
    y = x > FRAC_ONE ? x : FRAC_ONE;
    for (;;) {
        z = (s32)(((u32)y + (u32)divsh(x, y, 30)) >> 1);
        if (z >= y) return y;
        y = z;
    }
}

s32 deg_norm(s32 d)
{
    d %= DEG360;
    return d < 0 ? d + DEG360 : d;
}

void cordic_rot(s32 deg, s32 *cosv, s32 *sinv)
{
    s32 x = CORDIC_K, y = 0, z, t, zr, c, s;
    int i, flip = 0;
    z = deg_norm(deg);
    if (z > DEG180) z -= DEG360;                   /* (-180, 180] */
    if (z > DEG90) { z -= DEG180; flip = 1; }      /* CORDIC converges within +-99.9 degrees */
    else if (z < -DEG90) { z += DEG180; flip = 1; }
    if (z == 0 || z == DEG90 || z == -DEG90) {     /* the axes exactly: CORDIC's truncations leave sin 0 = -5 LSB */
        c = z ? 0 : FRAC_ONE; s = z == 0 ? 0 : z > 0 ? FRAC_ONE : -FRAC_ONE;
        if (flip) { c = -c; s = -s; }
        *cosv = c; *sinv = s; return;
    }
    z <<= 6;                                       /* Q16.16 -> Q9.22 */
    for (i = 0; i < CORDIC_N; i++) {
        t = x;
        if (z >= 0) { x -= y >> i; y += t >> i; z -= atan_deg[i]; }
        else        { x += y >> i; y -= t >> i; z += atan_deg[i]; }
    }
    zr = mulsh(z, D2R_Q30, 22);                    /* the residue, radians, Q2.30 */
    c = x - mulsh(y, zr, 30);
    s = y + mulsh(x, zr, 30);
    if (flip) { c = -c; s = -s; }
    *cosv = c; *sinv = s;
}

s32 cordic_atan2(s32 y, s32 x)
{
    s32 z = 0, t, add = 0;
    int i;
    if (x == 0 && y == 0) return 0;
    if (x == (s32)(-0x7FFFFFFFL - 1) || y == (s32)(-0x7FFFFFFFL - 1)) { x >>= 1; y >>= 1; }   /* (-x of INT_MIN overflows) */
    if (x < 0) { x = -x; y = -y; add = DEG180; }   /* now in the right half-plane */
    /* scale so the larger is in [2^27, 2^28): headroom for CORDIC's growth (x1.65), and precision */
    while (uabs(x) >= (1UL << 28) || uabs(y) >= (1UL << 28)) { x >>= 1; y >>= 1; }
    while (uabs(x) < (1UL << 27) && uabs(y) < (1UL << 27)) { x <<= 1; y <<= 1; }
    for (i = 0; i < CORDIC_N; i++) {
        t = x;
        if (y > 0) { x += y >> i; y -= t >> i; z += atan_deg[i]; }
        else       { x -= y >> i; y += t >> i; z -= atan_deg[i]; }
    }
    z += mulsh(divsh(y, x, 30), R2D_Q22, 30);      /* the residue: atan(y/x) = y/x this close to 0 */
    z = ((z + 32) >> 6) + add;                     /* Q9.22 -> Q16.16 */
    if (z > DEG180) z -= DEG360;
    if (z <= -DEG180) z += DEG360;
    return z;
}

s32 frac_acos(s32 c)
{
    if (c >= FRAC_ONE) return 0;
    if (c <= -FRAC_ONE) return DEG180;
    return cordic_atan2(frac_sqrt(FRAC_ONE - mulsh(c, c, 30)), c);
}

/* log2 by repeated squaring: normalise to [1, 2), and each squaring that
   passes 2 is one more bit of the fraction. Works in Q4.28 for headroom. */
s32 log2_frac(s32 x)
{
    u32 y = (u32)x;
    int m = 31, i;
    s32 r;
    if (x <= 0) return -0x7FFFFFFFL;
    while (!(y & (1UL << m))) m--;                 /* the top bit */
    r = (s32)(m - 30) << 16;                       /* the whole part */
    y = m >= 28 ? y >> (m - 28) : y << (28 - m);   /* [1, 2) in Q4.28 */
    for (i = 15; i >= 0; i--) {
        y = (u32)mulsh((s32)y, (s32)y, 28);
        if (y >= (2UL << 28)) { y >>= 1; r += 1L << i; }
    }
    return r;
}

#ifndef FIELD_EDITION
/* 2^f for f in [0, 1), Q2.30, as two lookups and one product: f's sixteen bits split into its high byte h and its low
   byte l, 2^f = 2^(h/256) * 2^(l/65536) -- each table 256 entries, rounded to the nearest (a generator, not a hand: the
   tables are 2^(k/256) and 2^(k/65536) times 2^30). Two roundings in all, where a bit at a time (16 products) had up
   to sixteen: faster, and nearer. 2 KB, and the counting's inner loop (modified Kamb, kernel density) the better for it */
static const s32 EXP2_HI[256] = {
    1073741824L, 1076653033L, 1079572136L, 1082499153L, 1085434106L, 1088377016L, 1091327906L, 1094286796L,
    1097253708L, 1100228665L, 1103211687L, 1106202798L, 1109202018L, 1112209370L, 1115224875L, 1118248556L,
    1121280436L, 1124320536L, 1127368878L, 1130425485L, 1133490379L, 1136563583L, 1139645120L, 1142735011L,
    1145833280L, 1148939949L, 1152055042L, 1155178580L, 1158310587L, 1161451085L, 1164600099L, 1167757650L,
    1170923762L, 1174098458L, 1177281762L, 1180473697L, 1183674286L, 1186883552L, 1190101520L, 1193328213L,
    1196563654L, 1199807867L, 1203060876L, 1206322705L, 1209593378L, 1212872918L, 1216161350L, 1219458698L,
    1222764986L, 1226080238L, 1229404479L, 1232737732L, 1236080024L, 1239431376L, 1242791816L, 1246161366L,
    1249540052L, 1252927899L, 1256324931L, 1259731174L, 1263146652L, 1266571390L, 1270005413L, 1273448747L,
    1276901417L, 1280363448L, 1283834865L, 1287315695L, 1290805962L, 1294305692L, 1297814910L, 1301333643L,
    1304861917L, 1308399756L, 1311947188L, 1315504238L, 1319070932L, 1322647296L, 1326233356L, 1329829140L,
    1333434672L, 1337049980L, 1340675091L, 1344310030L, 1347954824L, 1351609500L, 1355274085L, 1358948606L,
    1362633090L, 1366327563L, 1370032052L, 1373746586L, 1377471191L, 1381205894L, 1384950723L, 1388705706L,
    1392470869L, 1396246240L, 1400031848L, 1403827719L, 1407633882L, 1411450365L, 1415277195L, 1419114401L,
    1422962010L, 1426820052L, 1430688553L, 1434567544L, 1438457051L, 1442357104L, 1446267730L, 1450188960L,
    1454120821L, 1458063343L, 1462016553L, 1465980482L, 1469955159L, 1473940611L, 1477936870L, 1481943963L,
    1485961921L, 1489990772L, 1494030547L, 1498081275L, 1502142985L, 1506215708L, 1510299473L, 1514394310L,
    1518500250L, 1522617322L, 1526745556L, 1530884983L, 1535035634L, 1539197537L, 1543370725L, 1547555228L,
    1551751076L, 1555958300L, 1560176931L, 1564406999L, 1568648537L, 1572901575L, 1577166143L, 1581442275L,
    1585730000L, 1590029350L, 1594340357L, 1598663052L, 1602997467L, 1607343634L, 1611701585L, 1616071351L,
    1620452965L, 1624846459L, 1629251865L, 1633669214L, 1638098541L, 1642539877L, 1646993254L, 1651458706L,
    1655936265L, 1660425963L, 1664927835L, 1669441912L, 1673968228L, 1678506817L, 1683057710L, 1687620943L,
    1692196547L, 1696784557L, 1701385007L, 1705997930L, 1710623359L, 1715261330L, 1719911875L, 1724575029L,
    1729250827L, 1733939301L, 1738640488L, 1743354420L, 1748081133L, 1752820662L, 1757573041L, 1762338305L,
    1767116489L, 1771907628L, 1776711757L, 1781528911L, 1786359126L, 1791202437L, 1796058879L, 1800928489L,
    1805811301L, 1810707353L, 1815616678L, 1820539314L, 1825475297L, 1830424663L, 1835387448L, 1840363688L,
    1845353420L, 1850356681L, 1855373507L, 1860403934L, 1865448001L, 1870505744L, 1875577199L, 1880662405L,
    1885761398L, 1890874216L, 1896000896L, 1901141476L, 1906295993L, 1911464486L, 1916646992L, 1921843549L,
    1927054196L, 1932278970L, 1937517909L, 1942771053L, 1948038440L, 1953320108L, 1958616096L, 1963926443L,
    1969251188L, 1974590370L, 1979944027L, 1985312200L, 1990694927L, 1996092249L, 2001504204L, 2006930832L,
    2012372174L, 2017828268L, 2023299156L, 2028784876L, 2034285470L, 2039800978L, 2045331439L, 2050876895L,
    2056437387L, 2062012954L, 2067603638L, 2073209480L, 2078830522L, 2084466803L, 2090118366L, 2095785251L,
    2101467502L, 2107165158L, 2112878262L, 2118606857L, 2124350982L, 2130110682L, 2135885998L, 2141676973L };
static const s32 EXP2_LO[256] = {
    1073741824L, 1073753181L, 1073764537L, 1073775894L, 1073787251L, 1073798608L, 1073809965L, 1073821323L,
    1073832680L, 1073844038L, 1073855395L, 1073866753L, 1073878111L, 1073889469L, 1073900827L, 1073912185L,
    1073923544L, 1073934902L, 1073946261L, 1073957620L, 1073968978L, 1073980337L, 1073991697L, 1074003056L,
    1074014415L, 1074025775L, 1074037134L, 1074048494L, 1074059854L, 1074071214L, 1074082574L, 1074093934L,
    1074105294L, 1074116655L, 1074128015L, 1074139376L, 1074150737L, 1074162098L, 1074173459L, 1074184820L,
    1074196181L, 1074207542L, 1074218904L, 1074230266L, 1074241627L, 1074252989L, 1074264351L, 1074275713L,
    1074287076L, 1074298438L, 1074309800L, 1074321163L, 1074332526L, 1074343888L, 1074355251L, 1074366614L,
    1074377978L, 1074389341L, 1074400704L, 1074412068L, 1074423432L, 1074434795L, 1074446159L, 1074457523L,
    1074468888L, 1074480252L, 1074491616L, 1074502981L, 1074514345L, 1074525710L, 1074537075L, 1074548440L,
    1074559805L, 1074571170L, 1074582536L, 1074593901L, 1074605267L, 1074616632L, 1074627998L, 1074639364L,
    1074650730L, 1074662097L, 1074673463L, 1074684829L, 1074696196L, 1074707563L, 1074718929L, 1074730296L,
    1074741663L, 1074753030L, 1074764398L, 1074775765L, 1074787133L, 1074798500L, 1074809868L, 1074821236L,
    1074832604L, 1074843972L, 1074855340L, 1074866709L, 1074878077L, 1074889446L, 1074900814L, 1074912183L,
    1074923552L, 1074934921L, 1074946291L, 1074957660L, 1074969029L, 1074980399L, 1074991769L, 1075003138L,
    1075014508L, 1075025878L, 1075037248L, 1075048619L, 1075059989L, 1075071360L, 1075082730L, 1075094101L,
    1075105472L, 1075116843L, 1075128214L, 1075139585L, 1075150957L, 1075162328L, 1075173700L, 1075185072L,
    1075196443L, 1075207815L, 1075219187L, 1075230560L, 1075241932L, 1075253304L, 1075264677L, 1075276050L,
    1075287423L, 1075298795L, 1075310169L, 1075321542L, 1075332915L, 1075344288L, 1075355662L, 1075367036L,
    1075378409L, 1075389783L, 1075401157L, 1075412531L, 1075423906L, 1075435280L, 1075446654L, 1075458029L,
    1075469404L, 1075480779L, 1075492154L, 1075503529L, 1075514904L, 1075526279L, 1075537655L, 1075549030L,
    1075560406L, 1075571782L, 1075583158L, 1075594534L, 1075605910L, 1075617286L, 1075628663L, 1075640039L,
    1075651416L, 1075662793L, 1075674170L, 1075685547L, 1075696924L, 1075708301L, 1075719678L, 1075731056L,
    1075742434L, 1075753811L, 1075765189L, 1075776567L, 1075787945L, 1075799324L, 1075810702L, 1075822080L,
    1075833459L, 1075844838L, 1075856216L, 1075867595L, 1075878974L, 1075890354L, 1075901733L, 1075913112L,
    1075924492L, 1075935872L, 1075947251L, 1075958631L, 1075970011L, 1075981391L, 1075992772L, 1076004152L,
    1076015533L, 1076026913L, 1076038294L, 1076049675L, 1076061056L, 1076072437L, 1076083818L, 1076095200L,
    1076106581L, 1076117963L, 1076129344L, 1076140726L, 1076152108L, 1076163490L, 1076174872L, 1076186255L,
    1076197637L, 1076209020L, 1076220402L, 1076231785L, 1076243168L, 1076254551L, 1076265934L, 1076277318L,
    1076288701L, 1076300085L, 1076311468L, 1076322852L, 1076334236L, 1076345620L, 1076357004L, 1076368388L,
    1076379773L, 1076391157L, 1076402542L, 1076413926L, 1076425311L, 1076436696L, 1076448081L, 1076459466L,
    1076470852L, 1076482237L, 1076493623L, 1076505009L, 1076516394L, 1076527780L, 1076539166L, 1076550552L,
    1076561939L, 1076573325L, 1076584712L, 1076596098L, 1076607485L, 1076618872L, 1076630259L, 1076641646L };
s32 fix_exp2(s32 x)
{
    s32 r, ip;
    if (x >= FIX(15)) return 0x7FFFFFFFL;
    ip = x >> 16;                                        /* (floor, for negatives too) */
    r = mulsh(EXP2_HI[(x >> 8) & 255], EXP2_LO[x & 255], 30);
    /* r: 2^frac in Q2.30, in [1, 2); to Q16.16, scaled by 2^ip */
    ip += 16 - 30;
    return ip >= 0 ? r << ip : r >> -ip;
}

#endif
