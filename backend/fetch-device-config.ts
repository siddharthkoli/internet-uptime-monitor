// Setup type definitions for built-in Supabase Runtime APIs
import "jsr:@supabase/functions-js/edge-runtime.d.ts";
import { createClient } from 'jsr:@supabase/supabase-js@2';

Deno.serve(async (req)=>{
  if (req.method !== "GET") {
    return new Response("Method Not Allowed", {
      status: 405
    });
  }

  const deviceId = new URL(req.url).searchParams.get("device_id");

  const supabase = createClient(Deno.env.get("SUPABASE_URL"), Deno.env.get("SUPABASE_SERVICE_ROLE_KEY"));
  const {data, error} = await supabase.from("device_config").select("*").where("device_id", "eq", deviceId);

  if (error) {
    console.error(`Error while getting data from DB: ${error.message}`);
    return new Response(JSON.stringify(error), {
      status: 400
    });
  }
  return new Response(JSON.stringify(data));
});
