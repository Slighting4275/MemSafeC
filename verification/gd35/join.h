/* Paired models of the same three live typed slots at the first paste.
   The word and token labels do not describe the writer's residual frame
   or the event of the byte owner. Neither rival is a bindgen trace. */
static int demand35(void){
    Object31 body={1,1,1408,264,88,8,Token31};
    View31 left={{1,1,0,88},{1,2}}, right={{1,1,176,88},{3,2}};
    Action31 store={.op=Store31,.operand=left};
    Ref31 loan={1,1,8,1};
    if(access31(body,left,false)||access31(body,right,false)||
       apply31(&body,store,nullptr,0,nullptr,0)!=Good31||
       apply31(&body,store,nullptr,0,&loan,1)!=Escape31)return 2;
    Object31 bytes={2,1,3,3,1,1,Bytes31};
    View31 text={{2,1,0,3},{4,1}};
    if(access31(bytes,text,false))return 2;
    bytes.event++;
    if(access31(bytes,text,false)!=Stale31)return 2;
    fputs("OPEN pp.c:462 from 536/546 [12b,05c,06a]: readable slots do not entail exclusive left or current spelling event\n",stderr);
    return 75;
}
