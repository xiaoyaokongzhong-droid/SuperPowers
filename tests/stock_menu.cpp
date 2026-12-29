// Optional integration test. Point only at a trusted, extracted VISE Menu.
#undef NDEBUG
#include "options.hpp"
#include <cassert>
#include <iostream>
int wmain(int argc,wchar_t** argv) {
 if(argc!=2) return 2;
 HMODULE menu=LoadLibraryExW(argv[1],nullptr,LOAD_WITH_ALTERED_SEARCH_PATH);
 if(!menu){std::cerr<<"LoadLibrary error "<<GetLastError();return 1;}
 sp::Config cfg;sp::Menu settings;bool good=settings.attach(cfg);
 for(auto& r:settings.row)good=good&&r.handle!=0;
 if(good)std::cout<<"Registered "<<sp::Menu::rows<<" values on stock VISE Menu ABI."<<std::endl;
 settings.detach();
 FreeLibrary(menu);
 return good?0:1;
}
