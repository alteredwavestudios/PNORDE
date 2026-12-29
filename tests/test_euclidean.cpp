// PNORDE Euclidean rhythm tests: no JUCE/DAW needed.
// Compile on Windows or Linux with any C++17 compiler.
#include "../Source/PnordeEuclidean.h"
#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <vector>

#define CHECK(expr) do { if (!(expr)) { \
    std::cerr << "FAIL at line " << __LINE__ << ": " << #expr << "\n"; \
    return EXIT_FAILURE; } } while (false)

int main()
{
    using namespace PnordeEuclidean;
    const auto known = generate(8, 3, 0, 8);
    for (int i=0;i<8;++i) CHECK(known[i] == (i==0 || i==3 || i==6));

    // Exhaustive N, K and several rotations: the cycle has exactly K pulses,
    // with circular spacing never differing by more than one step.
    for (int n=1;n<=128;++n)
        for (int k=0;k<=n;++k)
            for (int rot: {0,1,5,127})
            {
                const auto p = generate(n,k,rot,n);
                CHECK(std::count(p.begin(),p.begin()+n,true)==k);
                for(int i=n;i<128;++i) CHECK(!p[i]);
                if (k > 1 && k < n)
                {
                    std::vector<int> hits;
                    for(int i=0;i<n;++i) if(p[i]) hits.push_back(i);
                    int smallest=n, largest=0;
                    for(int j=0;j<k;++j)
                    {
                        const int next=hits[(j+1)%k]+((j+1==k)?n:0);
                        const int distance=next-hits[j];
                        smallest=std::min(smallest,distance);
                        largest=std::max(largest,distance);
                    }
                    CHECK(largest-smallest<=1);
                }
            }
    // A smaller cycle can repeat over an existing, longer SEQ lane.
    const auto repeated = generate(5,2,0,16);
    for(int i=0;i<16;++i) CHECK(repeated[i] == pulseAt(i%5,5,2,0));
    CHECK(std::count(repeated.begin(), repeated.begin()+15,true)==6);
    // Empty and full rhythms, legal boundaries, and deterministic generation.
    const auto empty = generate(128,0,9,128);
    CHECK(std::count(empty.begin(),empty.end(),true)==0);
    CHECK(generate(128,128,13,128)==generate(128,128,13,128));
    CHECK(generate(16,5,3,128)==generate(16,5,3,128));
    std::cout << "PASS: Euclidean rhythm, all 128 lengths, pulse counts, rotation, spacing, repetition\n";
}
