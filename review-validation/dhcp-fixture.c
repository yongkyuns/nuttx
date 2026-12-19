
/* Test-only entry point to execute the actual native parser on target. */
int review_dhcp_pad(void)
{
  unsigned checks=0, failures=0;
  for (uint8_t type=2;type<=5;type+=3)
    {
      for (unsigned pads=0;pads<=4;pads++)
        {
          uint8_t msg[] = {0,0,0,0,53,1,type,51,4,0,0,14,16,255};
          struct dhcpc_state st = {0};
          uint8_t result=dhcpc_parseoptions(&st,msg+4-pads,sizeof(msg)-4+pads);
          checks++;
          failures += result!=type || st.lease_time!=3600;
        }
    }
  printf("APPS_PR1 valid_dhcp_offers_acks=%u failures=%u\n",checks,failures);
  return failures!=0;
}
