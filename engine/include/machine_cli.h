#pragma once

class MachineCli {
public:
    static bool requested(
        int argc,
        char* argv[]
    );

    static int run(
        int argc,
        char* argv[]
    );
};