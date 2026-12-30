# Builds the server (examplan.exe). Run it from the project folder:  ./build.ps1
# Needs g++ (MinGW-w64) on the PATH.
$sources = @("backend/main.cpp") + (Get-ChildItem backend/services/*.cpp, backend/storage/*.cpp, backend/server/*.cpp).FullName
g++ -std=c++17 -O2 -Wall -Wextra -static -pthread $sources backend/third_party/monocypher/monocypher.c -o examplan.exe -lws2_32
if ($LASTEXITCODE -eq 0) { "Built examplan.exe" } else { exit 1 }
