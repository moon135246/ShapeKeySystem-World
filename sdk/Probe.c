/* Win64 C ABI smoke test. Pass the absolute path of a trusted local build. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stddef.h>
#include "WorldShapeKeys.h"

int wmain(int argc,wchar_t** argv){
    if(argc!=2)return 2;
    HMODULE dll=LoadLibraryExW(argv[1],NULL,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dll)return 3;
    WSK_GetAPI query=(WSK_GetAPI)GetProcAddress(dll,WSK_EXPORT_NAME);
    if(!query)return 4;
    const uint32_t required=offsetof(WSK_API,weightRange);
    const WSK_API* api=query(WSK_ABI,required);
    if(!api||api->abi!=WSK_ABI||api->size<required||api->targetSize!=sizeof(WSK_Target)||
       api->actorSize!=sizeof(WSK_Actor)||api->entrySize!=sizeof(WSK_Entry)||api->keySize!=sizeof(WSK_Key)||
       api->editSize!=sizeof(WSK_Edit)||api->resultSize!=sizeof(WSK_Result)||api->signalSize!=sizeof(WSK_Signal)||
       api->claimSize!=sizeof(WSK_Claim))return 5;
    printf("C ABI %08x table=%u actor=%u key=%u entry=%u edit=%u result=%u claim=%u signal=%u\n",
         api->abi,api->size,api->actorSize,api->keySize,api->entrySize,api->editSize,
         api->resultSize,api->claimSize,api->signalSize);
    printf("features=%u WSK_EXTENDED_VALUE=%s\n",api->features,
           (api->features&WSK_EXTENDED_VALUE)?"yes":"no");
    if(api->actors(NULL,0)!=WSK_UNAVAILABLE)return 6;
    if(api->features&WSK_WEIGHT_RANGE){
        if(api->size<offsetof(WSK_API,weightRange)+sizeof(api->weightRange)||!api->weightRange||
           api->weightRange(-1)!=WSK_UNAVAILABLE||api->weightRange(2)!=WSK_UNAVAILABLE||
           api->weightRange(-2)!=WSK_INVALID||api->weightRange(3)!=WSK_INVALID)return 7;
        puts("PASS WSK_WEIGHT_RANGE unready and invalid modes");
    }
    puts("PASS ABI in standalone host");
    return 0;
}
